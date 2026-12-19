// `launcher_request(method, args)` — the one Tauri command the web side invokes.
// Everything here matches the method name surface defined in src/lib/bridge.ts.

use crate::{vodka, AppState};
use serde_json::{json, Value};
use std::path::PathBuf;
use tauri::{Emitter, State};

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
            let info = vodka::detect(&vodka::well_known_locations())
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
            // Phase 2: just honour a user-picked path for now. Real detection (common Xbox
            // Series install locations, SHA-256 against hosts/host-files) lands with the
            // hosts matrix.
            let mut s = state.inner.lock().await;
            if let Some(p) = s.local.game.game_path.as_ref() {
                if !PathBuf::from(p).exists() {
                    s.local.game.game_path = None;
                }
            }
            let detected = s.local.game.vodka_path.is_some() && s.local.game.game_path.is_some();
            s.local.game.detected = detected;
            let _ = s.save(&app);
            emit_update_state(&app, &*s);
            Ok(json!({ "detected": detected }))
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

            // Stage 1: connecting — show the user we picked up the request.
            stage(&app, &state, "connecting", Some(format!("Preparing hook for {}:{}", server.address, server.port))).await;
            notify(&app, "Preparing", Some(&format!("Copying TriniHook.dll into <vodka>\\mods\\")), "loading", Some("connect-stage"));

            let vodka_path = vodka_path.ok_or(vodka::LaunchError::VodkaMissing)?;
            let game_exe   = game_exe.ok_or(vodka::LaunchError::GameMissing)?;

            let hook_dll = std::env::current_exe().ok()
                .and_then(|p| p.parent().map(|q| q.join("TriniHook.dll")))
                .filter(|p| p.exists())
                .map(|p| p.display().to_string());

            // Stage 2: spawning vodka.
            notify(&app, "Spawning vodka.exe", Some(&format!("console=series-s, game={}", game_exe)), "loading", Some("connect-stage"));

            let pid = vodka::launch(&vodka::LaunchArgs {
                vodka_path,
                game_exe,
                console: "series-s".into(),
                hook_dll,
            })?;

            // Stage 3: handshake placeholder.
            stage(&app, &state, "authenticating", Some(format!("vodka PID {pid}, awaiting hook"))).await;
            notify(&app, "vodka started", Some(&format!("PID {pid} · waiting for TriniHook attach")), "success", Some("connect-stage"));

            {
                let mut s = state.inner.lock().await;
                s.last_server = Some(server.id.clone());
                let _ = s.save(&app);
                emit_update_state(&app, &*s);
            }

            Ok(json!({ "ok": true, "pid": pid }))
        }

        "launcher.disconnect" => {
            stage(&app, &state, "idle", None).await;
            notify(&app, "Disconnected", None, "info", None);
            Ok(json!({ "ok": true }))
        }

        "launcher.play_offline" => {
            Ok(json!({ "ok": true, "note": "offline launch hook comes with the game adapter" }))
        }

        "launcher.refresh" => {
            // Phase-2 stub — real directory fetch lives behind launcher.servers.
            Ok(json!({ "ok": true }))
        }

        "launcher.servers" => {
            let s = state.inner.lock().await;
            Ok(serde_json::to_value(&s.servers).unwrap())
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

fn emit_update_state(app: &tauri::AppHandle, s: &crate::state::LauncherState) {
    if let Err(e) = app.emit("launcher.update_state", s) {
        tracing::warn!(error = %e, "emit launcher.update_state failed");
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
