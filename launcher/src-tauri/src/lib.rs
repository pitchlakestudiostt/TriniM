// TriniM launcher backend. Exposes one Tauri command `launcher_request` whose first arg is a
// method name (`launcher.*`) — same shape as SixM's JSON-RPC bridge so the web code stays
// method-oriented and framework-independent.

mod state;
mod vodka;
mod rpc;

use std::sync::Arc;
use tauri::Manager;
use tokio::sync::{oneshot, Mutex};

/// Shared across every Tauri command handler. `client_kill` is Some when a trinim-client
/// child is alive; sending through it asks the stdout-pump task to kill the child and exit.
pub struct AppState {
    pub inner: Arc<Mutex<state::LauncherState>>,
    pub client_kill: Arc<Mutex<Option<oneshot::Sender<()>>>>,
    pub client_pid:  Arc<Mutex<Option<u32>>>,
}

#[cfg_attr(mobile, tauri::mobile_entry_point)]
pub fn run() {
    tracing_subscriber::fmt()
        .with_env_filter(tracing_subscriber::EnvFilter::from_default_env().add_directive("trinim_launcher=info".parse().unwrap()))
        .init();

    tauri::Builder::default()
        .plugin(tauri_plugin_dialog::init())
        .plugin(tauri_plugin_opener::init())
        .plugin(tauri_plugin_shell::init())
        .plugin(tauri_plugin_process::init())
        .setup(|app| {
            app.manage(AppState {
                inner:       Arc::new(Mutex::new(state::LauncherState::load(&app.handle()))),
                client_kill: Arc::new(Mutex::new(None)),
                client_pid:  Arc::new(Mutex::new(None)),
            });
            Ok(())
        })
        .invoke_handler(tauri::generate_handler![rpc::launcher_request])
        .run(tauri::generate_context!())
        .expect("error while running tauri application");
}
