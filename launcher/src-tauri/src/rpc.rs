// `launcher_request(method, args)` — the one Tauri command the web side invokes.
// Everything here matches the method name surface defined in src/lib/bridge.ts.

use crate::{vodka, AppState};
use serde_json::{json, Value};
use std::path::PathBuf;
use std::process::Stdio;
use tauri::{Emitter, State};
use tokio::io::{AsyncBufReadExt, AsyncReadExt as _, AsyncWriteExt, BufReader};
use tokio::net::TcpStream;
use tokio::process::Command;
use tokio::time::{timeout, Duration};

#[cfg(windows)]
use std::os::windows::process::CommandExt;

async fn probe_one(host: &str, port: u16, probe_timeout: Duration) -> Result<serde_json::Value, String> {
    let fut = async move {
        let addr = format!("{host}:{port}");
        let stream = TcpStream::connect(&addr).await.map_err(|e| e.to_string())?;
        // Split into independent read/write halves so we can read the welcome and send a
        // quit back-to-back without aliasing the same stream.
        let (read_half, mut write_half) = stream.into_split();
        let mut reader = BufReader::new(read_half);
        let mut line = String::new();
        reader.read_line(&mut line).await.map_err(|e| e.to_string())?;
        // Polite: tell the server we're done so it frees the session slot right away.
        let _ = write_half.write_all(b"{\"type\":\"quit\"}\n").await;
        let _ = write_half.shutdown().await;
        let parsed: serde_json::Value = serde_json::from_str(line.trim())
            .map_err(|e| format!("non-JSON reply: {e}"))?;
        Ok::<serde_json::Value, String>(parsed)
    };
    match timeout(probe_timeout, fut).await {
        Ok(Ok(v))  => Ok(v),
        Ok(Err(e)) => Err(e),
        Err(_)     => Err("probe timed out".into()),
    }
}

fn split_addr(raw: &str) -> Result<(String, u16), String> {
    let t = raw.trim();
    if let Some((h, p)) = t.rsplit_once(':') {
        let port: u16 = p.parse().map_err(|_| "bad port".to_string())?;
        if port == 0 { return Err("bad port".into()); }
        Ok((h.to_string(), port))
    } else {
        Ok((t.to_string(), 30120))
    }
}

/// Parse a `http://host[:port][/path]` URL into its parts.
fn split_url(url: &str) -> Result<(String, u16, String), String> {
    let rest = url.strip_prefix("http://").ok_or("only http:// is supported")?;
    let (hp, path) = match rest.find('/') {
        Some(i) => (&rest[..i], &rest[i..]),
        None    => (rest, "/"),
    };
    let (host, port) = match hp.rsplit_once(':') {
        Some((h, p)) => (h.to_string(), p.parse::<u16>().map_err(|_| "bad port")?),
        None         => (hp.to_string(), 80),
    };
    if host.is_empty() { return Err("missing host".into()); }
    Ok((host, port, path.to_string()))
}

/// Minimal HTTP/1.1 GET of a JSON endpoint. Dependency-free so we don't drag reqwest
/// into the launcher just for this. Reads up to 128 KiB of the response body.
async fn fetch_directory(url: &str, http_timeout: Duration) -> Result<Vec<serde_json::Value>, String> {
    let fut = async move {
        let (host, port, path) = split_url(url).map_err(|e| e.to_string())?;
        let addr = format!("{host}:{port}");
        let mut stream = TcpStream::connect(&addr).await.map_err(|e| e.to_string())?;
        let full_path = if path.is_empty() || path == "/" { "/v1/servers".to_string() } else {
            if path.ends_with("/v1/servers") { path } else { format!("{}/v1/servers", path.trim_end_matches('/')) }
        };
        let req = format!(
            "GET {full_path} HTTP/1.1\r\nHost: {host}\r\nUser-Agent: trinim-launcher/0.1\r\nAccept: application/json\r\nConnection: close\r\n\r\n");
        stream.write_all(req.as_bytes()).await.map_err(|e| e.to_string())?;
        let mut buf = Vec::with_capacity(16 * 1024);
        let mut chunk = [0u8; 4096];
        let mut read_total = 0usize;
        loop {
            use tokio::io::AsyncReadExt;
            let n = stream.read(&mut chunk).await.map_err(|e| e.to_string())?;
            if n == 0 { break; }
            buf.extend_from_slice(&chunk[..n]);
            read_total += n;
            if read_total >= 128 * 1024 { break; }
        }
        // Find "\r\n\r\n" to split headers from body.
        let sep = buf.windows(4).position(|w| w == b"\r\n\r\n").ok_or("malformed response")?;
        let body = &buf[sep + 4..];
        let v: serde_json::Value = serde_json::from_slice(body).map_err(|e| format!("bad json: {e}"))?;
        let servers = v.get("servers").and_then(|s| s.as_array()).cloned().unwrap_or_default();
        Ok::<Vec<serde_json::Value>, String>(servers)
    };
    match timeout(http_timeout, fut).await {
        Ok(Ok(v))  => Ok(v),
        Ok(Err(e)) => Err(e),
        Err(_)     => Err("directory timed out".into()),
    }
}

#[derive(Debug, thiserror::Error)]
pub enum RpcError {
    #[error("unknown method: {0}")]
    UnknownMethod(String),
    #[error("{0}")]
    Bad(String),
    #[error(transparent)]
    Launch(#[from] vodka::LaunchError),
    #[error(transparent)]
    Io(#[from] std::io::Error),
}

impl serde::Serialize for RpcError {
    fn serialize<S: serde::Serializer>(&self, s: S) -> Result<S::Ok, S::Error> {
        s.serialize_str(&self.to_string())
    }
}

#[tauri::command]
pub async fn launcher_request(
    method: String,
    args: Value,
    state: State<'_, AppState>,
    app: tauri::AppHandle,
) -> Result<Value, RpcError> {
    match method.as_str() {
        "launcher.state" => {
            let s = state.inner.lock().await;
            Ok(serde_json::to_value(&*s).unwrap())
        }

        "launcher.settings" => {
            let mut s = state.inner.lock().await;
            if let Some(v) = args.get("developer_mode").and_then(|v| v.as_bool()) { s.settings.developer_mode = v; }
            if let Some(v) = args.get("reduce_motion").and_then(|v| v.as_bool())  { s.settings.reduce_motion  = v; }
            if let Some(v) = args.get("launcher_language").and_then(|v| v.as_str()) { s.settings.launcher_language = Some(v.into()); }
            let _ = s.save(&app);
            emit_update_state(&app, &*s);
            Ok(json!({ "ok": true }))
        }

        "launcher.detect_vodka" => {
            let info = vodka::detect_vodka(&vodka::well_known_vodka_locations())
                .unwrap_or_default();
            let mut s = state.inner.lock().await;
            s.local.game.vodka_path = info.path.clone();
            s.local.game.vodka_version = info.version.clone();
            s.local.game.detected = info.path.is_some() && s.local.game.game_path.is_some();
            let _ = s.save(&app);
            emit_update_state(&app, &*s);
            Ok(serde_json::to_value(&info).unwrap())
        }

        "launcher.detect_game" => {
            // 1. Honour a user-picked path if it still points at a valid file.
            // 2. Otherwise walk well-known Xbox Series install directories.
            let mut s = state.inner.lock().await;
            let existing = s.local.game.game_path.clone();
            let resolved = existing.as_ref().and_then(|p| {
                let pb = PathBuf::from(p);
                if pb.join("game_scarlett_master.exe").is_file() { Some(pb) }
                else if pb.is_file() { pb.parent().map(|q| q.to_path_buf()) }
                else { None }
            });
            let info = match resolved {
                Some(dir) => vodka::detect_game(&[dir]),
                None      => vodka::detect_game(&vodka::well_known_game_locations()),
            };
            if info.detected {
                s.local.game.game_path = info.path.clone();
            }
            s.local.game.detected = s.local.game.vodka_path.is_some() && info.detected;
            let _ = s.save(&app);
            emit_update_state(&app, &*s);
            Ok(serde_json::to_value(&info).unwrap())
        }

        "launcher.test_vodka" => {
            let vodka_path = {
                let s = state.inner.lock().await;
                s.local.game.vodka_path.clone()
            };
            let p = vodka_path.ok_or_else(|| RpcError::Bad("vodka path not set".into()))?;
            let out = tokio::task::spawn_blocking(move || vodka::test_vodka(&p))
                .await
                .map_err(|e| RpcError::Bad(e.to_string()))?;
            match out {
                Ok(stdout) => Ok(json!({ "ok": true, "output": stdout })),
                Err(e)     => Ok(json!({ "ok": false, "error": e })),
            }
        }

        "launcher.pick_folder" => {
            use tauri_plugin_dialog::DialogExt;
            let kind = args.get("kind").and_then(|v| v.as_str()).unwrap_or("game").to_string();
            let kind_for_dialog = kind.clone();
            let chosen: Option<PathBuf> = tokio::task::spawn_blocking({
                let app = app.clone();
                move || {
                    app.dialog()
                        .file()
                        .set_title(format!("Pick the {kind_for_dialog} folder"))
                        .blocking_pick_folder()
                        .and_then(|p| p.into_path().ok())
                }
            }).await.map_err(|e| RpcError::Bad(e.to_string()))?;

            if let Some(path) = chosen {
                let mut s = state.inner.lock().await;
                match kind.as_str() {
                    "vodka" => s.local.game.vodka_path = Some(path.display().to_string()),
                    "game"  => s.local.game.game_path  = Some(path.display().to_string()),
                    other   => return Err(RpcError::Bad(format!("unknown kind: {other}"))),
                }
                let _ = s.save(&app);
                emit_update_state(&app, &*s);
                return Ok(json!({ "ok": true, "path": path.display().to_string() }));
            }
            Ok(json!({ "ok": false, "reason": "cancelled" }))
        }

        "launcher.connect" => {
            let server_id = args.get("server").and_then(|v| v.as_str())
                .ok_or_else(|| RpcError::Bad("missing `server`".into()))?
                .to_string();

            let (vodka_path, game_exe, server) = {
                let s = state.inner.lock().await;
                let server = s.servers.iter().find(|x| x.id == server_id)
                    .cloned()
                    .ok_or_else(|| RpcError::Bad(format!("unknown server: {server_id}")))?;
                (s.local.game.vodka_path.clone(), s.local.game.game_path.clone(), server)
            };

            stage(&app, &state, "connecting", Some(format!("Preparing hook for {}:{}", server.address, server.port))).await;
            notify(&app, "Preparing", Some("Copying TriniHook.dll into <vodka>\\mods\\"), "loading", Some("connect-stage"));

            // Locate TriniHook.dll — check next to the launcher, then walk upward to the
            // dev bin/ or build output.
            let hook_dll = {
                let mut found = None;
                if let Ok(exe) = std::env::current_exe() {
                    if let Some(dir) = exe.parent() {
                        let cand = [
                            dir.join("TriniHook.dll"),
                            dir.join("../../../../bin/TriniHook.dll"),
                            dir.join("../../../bin/TriniHook.dll"),
                            dir.join("../../bin/TriniHook.dll"),
                        ];
                        for p in cand { if p.is_file() { found = Some(p.display().to_string()); break; } }
                    }
                }
                found
            };

            let launch_pair = match (vodka_path.clone(), game_exe.clone()) {
                (Some(vp), Some(ge)) => {
                    notify(&app, "Spawning vodka.exe", Some(&format!("vodka.exe run {ge} --execute --console series-s")), "loading", Some("connect-stage"));
                    match vodka::launch(&vodka::LaunchArgs {
                        vodka_path: vp,
                        game_exe:   ge,
                        console:    "series-s".into(),
                        hook_dll,
                    }) {
                        Ok(pair) => Some(pair),
                        Err(e) => {
                            stage(&app, &state, "failed", Some(format!("vodka launch: {e}"))).await;
                            notify(&app, "Vodka launch failed", Some(&e.to_string()), "error", Some("connect-stage"));
                            return Ok(json!({ "ok": false, "error": e.to_string() }));
                        }
                    }
                }
                (None, _) => {
                    stage(&app, &state, "failed", Some("vodka path not set".into())).await;
                    notify(&app, "VODKA missing", Some("Pick your vodka-win64 folder on Installations."), "error", Some("connect-stage"));
                    return Ok(json!({ "ok": false, "error": "vodka path not set" }));
                }
                (_, None) => {
                    stage(&app, &state, "failed", Some("game path not set".into())).await;
                    notify(&app, "Game executable missing", Some("Pick your Xbox Series game folder on Installations."), "error", Some("connect-stage"));
                    return Ok(json!({ "ok": false, "error": "game path not set" }));
                }
            };

            let pid = launch_pair.as_ref().map(|(r, _)| r.pid);
            if let Some((r, _)) = &launch_pair {
                let desc = format!("PID {} · hook_copied={} · {}", r.pid, r.hook_copied, r.game_exe);
                notify(&app, "vodka started", Some(&desc), "success", Some("connect-stage"));
            }

            // Watch vodka — when it exits, flip state to disconnected and bring the
            // trinim-client down with it.
            if let Some((_, mut vodka_child)) = launch_pair {
                let state_watch = state.inner.clone();
                let kill_watch  = state.client_kill.clone();
                let app_watch   = app.clone();
                tokio::spawn(async move {
                    let status = vodka_child.wait().await.ok();
                    let mut s = state_watch.lock().await;
                    if s.connection.state != "disconnected" && s.connection.state != "failed" {
                        s.connection.state = "disconnected".into();
                        s.connection.message = Some(match &status {
                            Some(st) => format!("vodka.exe exited ({:?})", st.code()),
                            None     => "vodka.exe exited".into(),
                        });
                    }
                    emit_update_state(&app_watch, &*s);
                    drop(s);
                    // Also stop the companion client if it's still attached.
                    let tx = kill_watch.lock().await.take();
                    if let Some(tx) = tx { let _ = tx.send(()); }
                    notify(&app_watch, "Game exited", Some("vodka.exe closed"), "info", Some("vodka-exit"));
                });
            }

            // --- bridge: launch trinim-client and pipe its JSON events to the UI ----
            // First, make sure any previous child is gone — stacked clients would race on
            // the pipe and produce duplicate session events.
            terminate_client(&state).await;

            let client_exe = crate::state::LauncherState::find_client_exe();
            let server_addr = format!("{}:{}", server.address, server.port);

            if let Some(exe) = client_exe {
                stage(&app, &state, "authenticating", Some(format!("trinim-client → {server_addr}"))).await;

                let mut cmd = Command::new(&exe);
                cmd.arg("--adapter").arg("larp").arg("--transport").arg("tcp");
                if let Some(p) = pid { cmd.arg("--larp-pid").arg(p.to_string()); }
                cmd.arg(&server_addr)
                   .stdout(Stdio::piped())
                   .stderr(Stdio::piped())
                   .stdin(Stdio::null())
                   .kill_on_drop(true);
                #[cfg(windows)]
                cmd.creation_flags(0x0800_0000); // CREATE_NO_WINDOW

                match cmd.spawn() {
                    Err(e) => {
                        notify(&app, "Client spawn failed", Some(&e.to_string()), "error", Some("client-stream"));
                        stage(&app, &state, "failed", Some(format!("spawn: {e}"))).await;
                    }
                    Ok(mut child) => {
                        let child_pid = child.id();
                        if let Some(id) = child_pid { *state.client_pid.lock().await = Some(id); }

                        let (kill_tx, kill_rx) = tokio::sync::oneshot::channel::<()>();
                        *state.client_kill.lock().await = Some(kill_tx);

                        let app_for_task   = app.clone();
                        let state_for_task = state.inner.clone();
                        let kill_slot      = state.client_kill.clone();
                        let pid_slot       = state.client_pid.clone();
                        let session_name   = server.name.clone();
                        let addr_for_task  = server_addr.clone();

                        tokio::spawn(async move {
                            let stdout = child.stdout.take();
                            let stderr = child.stderr.take();

                            // stderr is drained in a side task so the OS pipe never fills.
                            if let Some(e) = stderr {
                                tokio::spawn(async move {
                                    let mut lines = BufReader::new(e).lines();
                                    while let Ok(Some(_)) = lines.next_line().await {}
                                });
                            }

                            let mut lines = stdout.map(|s| BufReader::new(s).lines());

                            tokio::select! {
                                _ = async {
                                    if let Some(l) = lines.as_mut() {
                                        while let Ok(Some(line)) = l.next_line().await {
                                            let parsed: serde_json::Value = serde_json::from_str(&line)
                                                .unwrap_or_else(|_| json!({ "raw": line }));
                                            handle_client_event(&app_for_task, &state_for_task,
                                                                &parsed, &session_name, &addr_for_task).await;
                                        }
                                    }
                                    let _ = child.wait().await;
                                } => {}
                                _ = kill_rx => {
                                    let _ = child.kill().await;
                                    let _ = child.wait().await;
                                    notify(&app_for_task, "Client stopped", None, "info", Some("client-stream"));
                                }
                            }

                            {
                                *kill_slot.lock().await = None;
                                *pid_slot.lock().await  = None;
                            }

                            let mut s = state_for_task.lock().await;
                            if s.connection.state != "disconnected" && s.connection.state != "failed" {
                                s.connection.state = "disconnected".into();
                                s.connection.message = Some("trinim-client exited".into());
                            }
                            emit_update_state(&app_for_task, &*s);
                        });
                    }
                }
            } else {
                notify(&app, "trinim-client missing",
                       Some("Build the C++ side (ops\\Build.ps1) so the launcher can bridge to the server."),
                       "warn", Some("connect-stage"));
                stage(&app, &state, "failed", Some("trinim-client.exe not found".into())).await;
            }

            {
                let mut s = state.inner.lock().await;
                s.last_server = Some(server.id.clone());
                let _ = s.save(&app);
                emit_update_state(&app, &*s);
            }

            Ok(json!({ "ok": true, "pid": pid, "bridged": true }))
        }

        "launcher.disconnect" => {
            terminate_client(&state).await;
            stage(&app, &state, "idle", None).await;
            notify(&app, "Disconnected", None, "info", None);
            Ok(json!({ "ok": true }))
        }

        "launcher.play_offline" => {
            Ok(json!({ "ok": true, "note": "offline launch hook comes with the game adapter" }))
        }

        "launcher.servers" => {
            let s = state.inner.lock().await;
            Ok(serde_json::to_value(&s.servers).unwrap())
        }

        "launcher.directory_fetch" => {
            // GET <url>/v1/servers through reqwest… we don't have reqwest. Keep it
            // dependency-free via a hand-rolled HTTP/1.1 GET on tokio::net::TcpStream.
            let url = args.get("url").and_then(|v| v.as_str())
                .ok_or_else(|| RpcError::Bad("missing `url`".into()))?.to_string();
            let timeout_ms = args.get("timeout_ms").and_then(|v| v.as_u64()).unwrap_or(5000);
            match fetch_directory(&url, Duration::from_millis(timeout_ms)).await {
                Ok(list) => Ok(json!({ "ok": true, "servers": list, "url": url })),
                Err(e)   => Ok(json!({ "ok": false, "error": e,     "url": url })),
            }
        }

        "launcher.probe_server" => {
            let addr = args.get("address").and_then(|v| v.as_str())
                .ok_or_else(|| RpcError::Bad("missing `address`".into()))?.to_string();
            let (host, port) = split_addr(&addr).map_err(RpcError::Bad)?;
            let timeout_ms = args.get("timeout_ms").and_then(|v| v.as_u64()).unwrap_or(3000);
            match probe_one(&host, port, Duration::from_millis(timeout_ms)).await {
                Ok(info) => Ok(json!({ "ok": true, "info": info, "host": host, "port": port })),
                Err(e)   => Ok(json!({ "ok": false, "error": e, "host": host, "port": port })),
            }
        }

        "launcher.add_server" => {
            let name    = args.get("name").and_then(|v| v.as_str()).unwrap_or("").to_string();
            let address = args.get("address").and_then(|v| v.as_str())
                .ok_or_else(|| RpcError::Bad("missing `address`".into()))?.to_string();
            let (host, port) = split_addr(&address).map_err(RpcError::Bad)?;

            // Probe up-front so entries we save already carry real metadata.
            let probe = probe_one(&host, port, Duration::from_millis(3000)).await.ok();
            let info  = probe.unwrap_or_else(|| serde_json::json!({}));
            let hostname = info.get("hostname").and_then(|v| v.as_str()).unwrap_or(if name.is_empty() { "Unnamed" } else { &name });
            let capacity = info.get("capacity").and_then(|v| v.as_u64()).map(|v| v as u32);
            let players  = info.get("players").and_then(|v| v.as_u64()).map(|v| v as u32);
            let mode     = info.get("mode").and_then(|v| v.as_str()).map(|s| s.to_string());

            let id = format!("manual-{}-{}", host.replace(['.', ':'], "_"), port);
            let server = crate::state::Server {
                id: id.clone(),
                name: hostname.to_string(),
                address: host,
                port,
                mode,
                region: Some("custom".into()),
                players,
                capacity,
                ping_ms: None,
                favourite: Some(true),
                tls_pin: None,
            };

            let mut s = state.inner.lock().await;
            if let Some(existing) = s.servers.iter_mut().find(|x| x.id == id) {
                *existing = server;
            } else {
                s.servers.push(server);
            }
            s.last_server = Some(id.clone());
            let _ = s.save(&app);
            emit_update_state(&app, &*s);
            Ok(json!({ "ok": true, "id": id }))
        }

        "launcher.remove_server" => {
            let id = args.get("id").and_then(|v| v.as_str())
                .ok_or_else(|| RpcError::Bad("missing `id`".into()))?.to_string();
            let mut s = state.inner.lock().await;
            s.servers.retain(|x| x.id != id);
            if s.last_server.as_deref() == Some(&id) { s.last_server = None; }
            let _ = s.save(&app);
            emit_update_state(&app, &*s);
            Ok(json!({ "ok": true }))
        }

        "launcher.refresh" => {
            // Re-probe every server in parallel and update counts.
            let addrs: Vec<(String, String, u16)> = {
                let s = state.inner.lock().await;
                s.servers.iter().map(|sv| (sv.id.clone(), sv.address.clone(), sv.port)).collect()
            };
            let mut handles = Vec::new();
            for (id, host, port) in addrs {
                handles.push(tokio::spawn(async move {
                    let r = probe_one(&host, port, Duration::from_millis(2500)).await;
                    (id, r.ok())
                }));
            }
            let mut updated = 0usize;
            for h in handles {
                if let Ok((id, Some(info))) = h.await {
                    let mut s = state.inner.lock().await;
                    if let Some(sv) = s.servers.iter_mut().find(|x| x.id == id) {
                        if let Some(p) = info.get("players").and_then(|v| v.as_u64())  { sv.players  = Some(p as u32); }
                        if let Some(c) = info.get("capacity").and_then(|v| v.as_u64()) { sv.capacity = Some(c as u32); }
                        if let Some(m) = info.get("mode").and_then(|v| v.as_str())    { sv.mode = Some(m.to_string()); }
                        if let Some(h) = info.get("hostname").and_then(|v| v.as_str()){
                            if !h.is_empty() { sv.name = h.to_string(); }
                        }
                        updated += 1;
                    }
                }
            }
            let s = state.inner.lock().await;
            emit_update_state(&app, &*s);
            Ok(json!({ "ok": true, "updated": updated }))
        }

        "launcher.hardware" => Ok(json!({
            "os": std::env::consts::OS,
            "arch": std::env::consts::ARCH,
            "cpu_count": num_cpus_fallback(),
        })),

        "launcher.diagnostics" => Ok(json!({
            "version": env!("CARGO_PKG_VERSION"),
            "build_profile": if cfg!(debug_assertions) { "debug" } else { "release" },
        })),

        "launcher.account" => {
            // Phase-2 stub: just toggle the state so the UI exercises both sides.
            let mut s = state.inner.lock().await;
            let action = args.get("action").and_then(|v| v.as_str()).unwrap_or("");
            s.account.state = match action {
                "sign-in"  => "signed_in".into(),
                "sign-out" => "signed_out".into(),
                _ => s.account.state.clone(),
            };
            emit_update_state(&app, &*s);
            Ok(json!({ "ok": true }))
        }

        // Catch-all for methods declared in bridge.ts that don't have an implementation
        // yet. Returning `{ ok: true, todo: method }` keeps the UI usable without faking data.
        other => Ok(json!({ "ok": true, "todo": other })),
    }
}

/// Signals the stdout-pump task to kill its child and exit. Idempotent.
async fn terminate_client(state: &State<'_, AppState>) {
    let tx = state.client_kill.lock().await.take();
    if let Some(tx) = tx { let _ = tx.send(()); }
}

fn emit_update_state(app: &tauri::AppHandle, s: &crate::state::LauncherState) {
    if let Err(e) = app.emit("launcher.update_state", s) {
        tracing::warn!(error = %e, "emit launcher.update_state failed");
    }
}

/// Apply one JSON event line produced by trinim-client to the launcher state.
/// Forwards everything the user cares about to the notification channel too.
async fn handle_client_event(
    app: &tauri::AppHandle,
    inner: &std::sync::Arc<tokio::sync::Mutex<crate::state::LauncherState>>,
    msg: &serde_json::Value,
    session_name: &str,
    server_addr: &str,
) {
    let type_ = msg.get("type").and_then(|v| v.as_str()).unwrap_or("");
    match type_ {
        "adapter" => {
            notify(app, "Client up", Some(&format!("adapter={}", msg.get("adapter").and_then(|v| v.as_str()).unwrap_or("?"))), "info", Some("client-stream"));
        }
        "connected" => {
            let mut s = inner.lock().await;
            s.connection.state = "synchronising_world".into();
            s.connection.message = Some(format!("TCP {server_addr}"));
            emit_update_state(app, &*s);
            notify(app, "TCP connected", Some(server_addr), "success", Some("client-stream"));
        }
        "login" => { notify(app, "Credential staged", None, "info", Some("client-stream")); }
        "session.authenticated" | "server_event" => {
            // The client wraps server messages as {"type": "server_event", "server": {...}}
            // older variants may also emit the raw "session.authenticated" type.
            let (server_type, payload) = match (msg.get("server"), type_) {
                (Some(p), _) => (p.get("type").and_then(|v| v.as_str()).unwrap_or(""), p.clone()),
                (None, t)    => (t, msg.clone()),
            };
            if server_type == "welcome" {
                let hostname = payload.get("hostname").and_then(|v| v.as_str()).unwrap_or(session_name);
                let mut s = inner.lock().await;
                s.connection.state = "authenticating".into();
                s.connection.message = Some(format!("welcomed by {hostname}"));
                emit_update_state(app, &*s);
                notify(app, "Server welcome", Some(hostname), "success", Some("client-stream"));
            } else if server_type == "session.authenticated" {
                let mut s = inner.lock().await;
                s.connection.state = "connected".into();
                s.connection.message = Some(format!("session {}", payload.get("session").map(|v| v.to_string()).unwrap_or_default()));
                emit_update_state(app, &*s);
                notify(app, "Session authenticated", None, "success", Some("client-stream"));
            } else if server_type == "pong" {
                let players = payload.get("players").and_then(|v| v.as_u64()).unwrap_or(0);
                notify(app, "Server heartbeat", Some(&format!("{players} players online")), "info", Some("heartbeat"));
            } else if server_type == "chat.line" {
                let from = payload.get("from").and_then(|v| v.as_str()).unwrap_or("?");
                let text = payload.get("text").and_then(|v| v.as_str()).unwrap_or("");
                notify(app, from, Some(text), "info", None);
            }
        }
        "stopped" | "leaving" => {
            let mut s = inner.lock().await;
            s.connection.state = "disconnected".into();
            s.connection.message = msg.get("reason").and_then(|v| v.as_str()).map(|s| s.to_string());
            emit_update_state(app, &*s);
        }
        "hook.attaching" => {
            let pid = msg.get("pid").and_then(|v| v.as_u64()).unwrap_or(0);
            notify(app, "Attaching to hook", Some(&format!("game PID {pid}")), "loading", Some("hook-attach"));
        }
        "hook.attached" => {
            let pid = msg.get("pid").and_then(|v| v.as_u64()).unwrap_or(0);
            notify(app, "TriniHook attached", Some(&format!("game PID {pid}")), "success", Some("hook-attach"));
        }
        "hook.attach_failed" => {
            let err = msg.get("error").and_then(|v| v.as_str()).unwrap_or("?");
            notify(app, "Hook attach failed", Some(err), "warn", Some("hook-attach"));
        }
        "hook" => {
            // Payload is the inner frame the hook sent us. hook.hello is the first one.
            if let Some(ev) = msg.get("event") {
                let hook_type = ev.get("type").and_then(|v| v.as_str()).unwrap_or("");
                if hook_type == "hook.hello" {
                    let pid  = ev.get("pid").map(|v| v.to_string()).unwrap_or_default();
                    let host = ev.get("game").and_then(|g| g.get("module")).and_then(|v| v.as_str()).unwrap_or("?");
                    notify(app, "Hook says hi", Some(&format!("pid={pid} host={host}")), "info", Some("hook-hello"));
                } else if ev.get("id").is_some() && ev.get("result").is_some() {
                    // Replies to our requests (ping / game.info / etc.). Surface the
                    // host module so the user sees real evidence.
                    if let Some(host) = ev.get("result").and_then(|r| r.get("host")).and_then(|h| h.get("module")).and_then(|v| v.as_str()) {
                        notify(app, "Hook game.info", Some(host), "info", Some("hook-game-info"));
                    }
                }
            }
        }
        _ => {}
    }
}

/// Push a one-line progress notification into the sonner toast channel on the frontend.
/// `id` lets the frontend update an in-progress toast in place.
fn notify(app: &tauri::AppHandle, title: &str, description: Option<&str>, kind: &str, id: Option<&str>) {
    let payload = json!({
        "title": title,
        "description": description,
        "kind": kind,
        "id": id,
    });
    if let Err(e) = app.emit("launcher.notify", payload) {
        tracing::warn!(error = %e, "emit launcher.notify failed");
    }
}

/// Mutate connection stage, persist, and emit a full state refresh so every reactive
/// surface updates in lock-step.
async fn stage(
    app: &tauri::AppHandle,
    state: &tauri::State<'_, AppState>,
    s_state: &str,
    message: Option<String>,
) {
    let mut s = state.inner.lock().await;
    s.connection.state = s_state.into();
    s.connection.message = message;
    let _ = s.save(app);
    emit_update_state(app, &*s);
}

fn num_cpus_fallback() -> usize {
    std::thread::available_parallelism().map(|n| n.get()).unwrap_or(1)
}
