// Launcher state — the one object the web side reads via `launcher.state`. Persists under
// %APPDATA%\TriniM\launcher-state.json when the user changes settings.

use serde::{Deserialize, Serialize};
use std::path::PathBuf;
use tauri::{AppHandle, Manager};

#[derive(Default, Serialize, Deserialize, Clone)]
pub struct Settings {
    pub developer_mode: bool,
    pub reduce_motion: bool,
    pub launcher_language: Option<String>,
}

#[derive(Default, Serialize, Deserialize, Clone)]
pub struct GameDetection {
    pub vodka_path: Option<String>,
    pub vodka_version: Option<String>,
    pub game_path: Option<String>,
    pub game_version: Option<String>,
    pub detected: bool,
}

#[derive(Default, Serialize, Deserialize, Clone)]
pub struct Local {
    pub game: GameDetection,
}

#[derive(Default, Serialize, Deserialize, Clone)]
pub struct Connection {
    pub state: String,
    pub message: Option<String>,
}

#[derive(Default, Serialize, Deserialize, Clone)]
pub struct Account {
    pub state: String,
    pub display_name: Option<String>,
    pub email: Option<String>,
}

#[derive(Serialize, Deserialize, Clone)]
pub struct Server {
    pub id: String,
    pub name: String,
    pub address: String,
    pub port: u16,
    pub mode: Option<String>,
    pub region: Option<String>,
    pub players: Option<u32>,
    pub capacity: Option<u32>,
    pub ping_ms: Option<u32>,
    pub favourite: Option<bool>,
    pub tls_pin: Option<String>,
}

#[derive(Default, Serialize, Deserialize, Clone)]
pub struct LauncherState {
    pub servers: Vec<Server>,
    pub settings: Settings,
    pub connection: Connection,
    pub local: Local,
    pub last_server: Option<String>,
    pub client_available: bool,
    pub account: Account,
}

impl LauncherState {
    pub fn load(app: &AppHandle) -> Self {
        let mut s = match std::fs::read_to_string(Self::path(app)) {
            Ok(text) => serde_json::from_str::<Self>(&text).unwrap_or_default(),
            Err(_) => Self::default(),
        };
        if s.connection.state.is_empty() { s.connection.state = "idle".into(); }
        if s.account.state.is_empty()    { s.account.state    = "unavailable".into(); }
        // Seed with a local dev server so the UI isn't empty on first run.
        if s.servers.is_empty() {
            s.servers.push(Server {
                id: "local-dev".into(),
                name: "TriniM Dev Freeroam".into(),
                address: "127.0.0.1".into(),
                port: 30120,
                mode: Some("freeroam".into()),
                region: Some("local".into()),
                players: Some(0),
                capacity: Some(8),
                ping_ms: Some(1),
                favourite: Some(true),
                tls_pin: None,
            });
            s.last_server = Some("local-dev".into());
        }
        s.client_available = Self::find_client_exe().is_some();
        s
    }

    pub fn save(&self, app: &AppHandle) -> std::io::Result<()> {
        let path = Self::path(app);
        if let Some(parent) = path.parent() { std::fs::create_dir_all(parent)?; }
        std::fs::write(path, serde_json::to_vec_pretty(self).unwrap())
    }

    pub fn path(app: &AppHandle) -> PathBuf {
        app.path().app_data_dir()
            .unwrap_or_else(|_| PathBuf::from("."))
            .join("launcher-state.json")
    }

    pub fn find_client_exe() -> Option<PathBuf> {
        // Priority:
        //   1. Next to the launcher exe (distribution layout)
        //   2. <repo-root>/bin/trinim-client.exe (unified dev mirror)
        //   3. build/msvc-release/bin/trinim-client.exe (CMake default)
        //   4. CWD fallback
        let mut candidates: Vec<PathBuf> = Vec::new();

        if let Ok(self_exe) = std::env::current_exe() {
            if let Some(dir) = self_exe.parent() {
                candidates.push(dir.join("trinim-client.exe"));
                let mut d = dir.to_path_buf();
                for _ in 0..8 {
                    candidates.push(d.join("bin/trinim-client.exe"));
                    candidates.push(d.join("build/msvc-release/bin/trinim-client.exe"));
                    if !d.pop() { break; }
                }
            }
        }
        candidates.push(PathBuf::from("./bin/trinim-client.exe"));
        candidates.push(PathBuf::from("./trinim-client.exe"));
        candidates.into_iter().find(|p| p.exists())
    }
}
