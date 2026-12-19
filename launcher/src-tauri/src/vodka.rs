// Vodka integration: detect `vodka-win64\vodka.exe`, parse its version from CHANGELOG, and
// start the game with its documented command line:
//
//    vodka.exe run <game.exe> --execute --console series-s
//
// The launcher sets the LARP_* env vars that SixM/Prepare-FreeroamHost.ps1 sets, plus
// drops our hook DLL into `<vodka>\mods\TriniHook.dll` before launch.

use serde::{Deserialize, Serialize};
use std::path::{Path, PathBuf};

const VODKA_FILES: &[&str] = &["vodka.exe", "vodka-launcher.exe", "CHANGELOG.md", "README.md"];

#[derive(Default, Serialize, Deserialize, Clone)]
pub struct VodkaInfo {
    pub path: Option<String>,
    pub version: Option<String>,
    pub has_launcher: bool,
    pub mods_dir: Option<String>,
}

pub fn detect(candidate_dirs: &[PathBuf]) -> Option<VodkaInfo> {
    for dir in candidate_dirs {
        if !dir.is_dir() { continue; }
        if VODKA_FILES.iter().any(|f| dir.join(f).exists()) || dir.join("vodka.exe").exists() {
            let changelog = dir.join("CHANGELOG.md");
            let version = read_version(&changelog);
            let mods_dir = dir.join("mods");
            return Some(VodkaInfo {
                path: Some(dir.display().to_string()),
                version,
                has_launcher: dir.join("vodka-launcher.exe").exists(),
                mods_dir: Some(mods_dir.display().to_string()),
            });
        }
    }
    None
}

pub fn well_known_locations() -> Vec<PathBuf> {
    let mut out = Vec::new();
    if let Some(home) = dirs::home_dir() {
        out.extend([
            home.join("Videos").join("vodka-win64"),
            home.join("Downloads").join("vodka-win64"),
            home.join("Desktop").join("vodka-win64"),
            home.join("vodka-win64"),
            home.join("Games").join("vodka-win64"),
        ]);
    }
    if let Some(pf) = std::env::var_os("ProgramFiles") {
        out.push(PathBuf::from(pf).join("VODKA"));
    }
    out
}

fn read_version(changelog: &Path) -> Option<String> {
    let text = std::fs::read_to_string(changelog).ok()?;
    // First `## X.Y.Z` heading is the current version per vodka's CHANGELOG format.
    for line in text.lines().take(50) {
        let t = line.trim_start();
        if let Some(rest) = t.strip_prefix("## ") {
            let v = rest.split(|c: char| c.is_whitespace() || c == '-').next()?;
            return Some(v.to_string());
        }
    }
    None
}

#[derive(Debug, thiserror::Error)]
pub enum LaunchError {
    #[error("vodka not detected — set it on the Installations page")]
    VodkaMissing,
    #[error("game executable not detected — set it on the Installations page")]
    GameMissing,
    #[error("hook DLL missing beside the launcher: {0}")]
    HookMissing(String),
    #[error("io: {0}")]
    Io(#[from] std::io::Error),
}

#[derive(Serialize, Deserialize, Clone)]
pub struct LaunchArgs {
    pub vodka_path: String,
    pub game_exe: String,
    pub console: String,  // "series-s" or "series-x"
    pub hook_dll: Option<String>,
}

pub fn launch(args: &LaunchArgs) -> Result<u32, LaunchError> {
    let vodka_dir = PathBuf::from(&args.vodka_path);
    let vodka_exe = vodka_dir.join("vodka.exe");
    if !vodka_exe.exists() { return Err(LaunchError::VodkaMissing); }
    if !PathBuf::from(&args.game_exe).exists() { return Err(LaunchError::GameMissing); }

    // Place our hook into vodka's mods folder, overwriting any previous copy.
    if let Some(ref hook) = args.hook_dll {
        let hook_src = PathBuf::from(hook);
        if !hook_src.exists() { return Err(LaunchError::HookMissing(hook.clone())); }
        let mods_dir = vodka_dir.join("mods");
        std::fs::create_dir_all(&mods_dir)?;
        std::fs::copy(&hook_src, mods_dir.join("TriniHook.dll"))?;
    }

    let mut cmd = std::process::Command::new(&vodka_exe);
    cmd.current_dir(&vodka_dir)
       .arg("run").arg(&args.game_exe)
       .arg("--execute")
       .arg("--console").arg(&args.console);
    // Mirror the stable LARP_* keys SixM sets. Vodka ignores unknowns, so this is safe.
    cmd.env("LARP_SAFE_MODE", "0");

    let child = cmd.spawn()?;
    Ok(child.id())
}
