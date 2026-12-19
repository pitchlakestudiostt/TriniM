// Vodka integration — detection, verification, launch.
//
// vodka's documented launch form (from its README) is:
//
//     vodka.exe run <game.exe> --execute --console series-s
//
// This module replicates that call verbatim, plus:
//   * walks the user's well-known folders to find vodka-win64
//   * walks common Xbox Series install paths for game_scarlett_master.exe
//   * verifies each exe exists and is a real PE32+ before launch
//   * reads vodka's version from CHANGELOG.md
//   * drops TriniHook.dll into <vodka>\mods\ so the in-process bridge comes online
//   * returns rich diagnostics on every failure path

use serde::{Deserialize, Serialize};
use std::{fs, path::{Path, PathBuf}};

const VODKA_FILES: &[&str] = &["vodka.exe", "vodka-launcher.exe", "CHANGELOG.md", "README.md"];

#[derive(Default, Serialize, Deserialize, Clone, Debug)]
pub struct VodkaInfo {
    pub path:         Option<String>,
    pub version:      Option<String>,
    pub exe:          Option<String>,
    pub exe_size:     Option<u64>,
    pub has_launcher: bool,
    pub mods_dir:     Option<String>,
    pub probe_ok:     bool,
    pub probe_error:  Option<String>,
}

#[derive(Default, Serialize, Deserialize, Clone, Debug)]
pub struct GameInfo {
    pub path:        Option<String>,    // folder containing game_scarlett_master.exe
    pub exe:         Option<String>,    // full path to game_scarlett_master.exe
    pub exe_size:    Option<u64>,
    pub detected:    bool,
    pub error:       Option<String>,
}

pub fn detect_vodka(candidate_dirs: &[PathBuf]) -> Option<VodkaInfo> {
    for dir in candidate_dirs {
        if !dir.is_dir() { continue; }
        // vodka.exe is the only thing we really need to call it a vodka install.
        let vodka_exe = dir.join("vodka.exe");
        if !vodka_exe.is_file() { continue; }

        let (probe_ok, probe_error) = verify_pe(&vodka_exe);
        let exe_size = fs::metadata(&vodka_exe).ok().map(|m| m.len());

        let changelog = dir.join("CHANGELOG.md");
        let version = read_version(&changelog);
        let mods_dir = dir.join("mods");
        let _ = fs::create_dir_all(&mods_dir);

        let marker_present = VODKA_FILES.iter().filter(|f| dir.join(f).exists()).count();
        if marker_present < 2 {
            // Looks like just an isolated vodka.exe — still accept it but warn in diag.
            return Some(VodkaInfo {
                path:         Some(dir.display().to_string()),
                version,
                exe:          Some(vodka_exe.display().to_string()),
                exe_size,
                has_launcher: dir.join("vodka-launcher.exe").is_file(),
                mods_dir:     Some(mods_dir.display().to_string()),
                probe_ok,
                probe_error:  probe_error.or(Some("suspicious layout — only vodka.exe present".into())),
            });
        }

        return Some(VodkaInfo {
            path:         Some(dir.display().to_string()),
            version,
            exe:          Some(vodka_exe.display().to_string()),
            exe_size,
            has_launcher: dir.join("vodka-launcher.exe").is_file(),
            mods_dir:     Some(mods_dir.display().to_string()),
            probe_ok,
            probe_error,
        });
    }
    None
}

pub fn detect_game(candidate_dirs: &[PathBuf]) -> GameInfo {
    for dir in candidate_dirs {
        if !dir.is_dir() { continue; }
        let exe = dir.join("game_scarlett_master.exe");
        if exe.is_file() {
            let size = fs::metadata(&exe).ok().map(|m| m.len());
            return GameInfo {
                path:     Some(dir.display().to_string()),
                exe:      Some(exe.display().to_string()),
                exe_size: size,
                detected: true,
                error:    None,
            };
        }
    }
    GameInfo {
        detected: false,
        error:    Some("game_scarlett_master.exe not found in any well-known location".into()),
        ..Default::default()
    }
}

pub fn well_known_vodka_locations() -> Vec<PathBuf> {
    let mut out = Vec::new();
    if let Some(home) = dirs::home_dir() {
        out.extend([
            home.join("Videos").join("vodka-win64"),
            home.join("Downloads").join("vodka-win64"),
            home.join("Desktop").join("vodka-win64"),
            home.join("vodka-win64"),
            home.join("Games").join("vodka-win64"),
            home.join("Documents").join("vodka-win64"),
        ]);
    }
    if let Some(pf)   = std::env::var_os("ProgramFiles")       { out.push(PathBuf::from(pf).join("VODKA")); }
    if let Some(pf86) = std::env::var_os("ProgramFiles(x86)")  { out.push(PathBuf::from(pf86).join("VODKA")); }
    // Also scan root drives for a top-level vodka-win64 — some users drop it on D:\ or F:\
    for letter in ['C', 'D', 'E', 'F', 'G', 'H'] {
        out.push(PathBuf::from(format!("{letter}:\\vodka-win64")));
        out.push(PathBuf::from(format!("{letter}:\\VODKA")));
    }
    out
}

pub fn well_known_game_locations() -> Vec<PathBuf> {
    // Xbox Series title is installed under various paths depending on the source.
    let mut out = Vec::new();
    if let Some(home) = dirs::home_dir() {
        out.extend([
            home.join("Games").join("Xbox Series Title"),
            home.join("Documents").join("Xbox Series Title"),
            home.join("Downloads").join("Xbox Series Title"),
            home.join("Videos").join("Xbox Series Title"),
        ]);
    }
    if let Some(pf) = std::env::var_os("ProgramFiles") {
        out.push(PathBuf::from(pf).join("Xbox Series Title"));
    }
    for letter in ['C', 'D', 'E', 'F', 'G', 'H'] {
        out.push(PathBuf::from(format!("{letter}:\\Games\\Xbox Series Title")));
        out.push(PathBuf::from(format!("{letter}:\\Xbox Series Title")));
    }
    out
}

fn read_version(changelog: &Path) -> Option<String> {
    let text = fs::read_to_string(changelog).ok()?;
    for line in text.lines().take(50) {
        let t = line.trim_start();
        if let Some(rest) = t.strip_prefix("## ") {
            let v = rest.split(|c: char| c.is_whitespace() || c == '-').next()?;
            return Some(v.to_string());
        }
    }
    None
}

/// Basic PE verification: open file, check DOS stub signature, follow e_lfanew to the
/// NT signature. Doesn't verify sections — just makes sure this is a Windows exe at all.
fn verify_pe(path: &Path) -> (bool, Option<String>) {
    let mut data = match fs::read(path) {
        Ok(d) => d,
        Err(e) => return (false, Some(format!("read failed: {e}"))),
    };
    data.truncate(1024); // we only need the headers
    if data.len() < 64 { return (false, Some("file too small".into())); }
    if &data[0..2] != b"MZ" { return (false, Some("not a DOS/PE image".into())); }
    let e_lfanew = u32::from_le_bytes([data[60], data[61], data[62], data[63]]) as usize;
    if e_lfanew + 4 > data.len() { return (false, Some("e_lfanew out of range".into())); }
    if &data[e_lfanew..e_lfanew + 4] != b"PE\0\0" {
        return (false, Some("missing PE signature".into()));
    }
    (true, None)
}

#[derive(Debug, thiserror::Error)]
pub enum LaunchError {
    #[error("vodka folder not set — pick it on the Installations page")]
    VodkaMissing,
    #[error("vodka.exe doesn't look like a Windows binary: {0}")]
    VodkaBad(String),
    #[error("game executable not set — pick it on the Installations page")]
    GameMissing,
    #[error("game executable doesn't look like a Windows binary: {0}")]
    GameBad(String),
    #[error("hook DLL missing beside the launcher — build the C++ side first")]
    HookMissing,
    #[error("mods folder write failed: {0}")]
    HookCopy(String),
    #[error("vodka.exe spawn failed: {0}")]
    Spawn(std::io::Error),
}

#[derive(Serialize, Deserialize, Clone, Debug)]
pub struct LaunchArgs {
    pub vodka_path: String,
    pub game_exe:   String,     // either a folder or the exe itself
    pub console:    String,     // "series-s" or "series-x"
    pub hook_dll:   Option<String>,
}

#[derive(Serialize, Deserialize, Clone, Debug)]
pub struct LaunchResult {
    pub pid:         u32,
    pub vodka_exe:   String,
    pub game_exe:    String,
    pub hook_copied: bool,
    pub console:     String,
}

pub fn launch(args: &LaunchArgs) -> Result<LaunchResult, LaunchError> {
    let vodka_dir = PathBuf::from(&args.vodka_path);
    let vodka_exe = vodka_dir.join("vodka.exe");

    if !vodka_exe.is_file() { return Err(LaunchError::VodkaMissing); }
    let (ok, why) = verify_pe(&vodka_exe);
    if !ok { return Err(LaunchError::VodkaBad(why.unwrap_or_default())); }

    // Resolve the game exe — either the file directly, or a folder containing it.
    let mut game_exe_path = PathBuf::from(&args.game_exe);
    if game_exe_path.is_dir() {
        game_exe_path = game_exe_path.join("game_scarlett_master.exe");
    }
    if !game_exe_path.is_file() { return Err(LaunchError::GameMissing); }
    let (ok, why) = verify_pe(&game_exe_path);
    if !ok { return Err(LaunchError::GameBad(why.unwrap_or_default())); }

    // Drop the hook DLL into vodka's mods/ so the loader picks it up on PROCESS_ATTACH.
    let mut hook_copied = false;
    if let Some(hook) = &args.hook_dll {
        let hook_src = PathBuf::from(hook);
        if !hook_src.is_file() { return Err(LaunchError::HookMissing); }
        let mods_dir = vodka_dir.join("mods");
        fs::create_dir_all(&mods_dir).map_err(|e| LaunchError::HookCopy(e.to_string()))?;
        fs::copy(&hook_src, mods_dir.join("TriniHook.dll"))
            .map_err(|e| LaunchError::HookCopy(e.to_string()))?;
        hook_copied = true;
    }

    // Build the exact CLI vodka's own launcher uses.
    let console = if args.console.is_empty() { "series-s" } else { &args.console };
    let mut cmd = std::process::Command::new(&vodka_exe);
    cmd.current_dir(&vodka_dir)
       .arg("run").arg(&game_exe_path)
       .arg("--execute")
       .arg("--console").arg(console);

    // Mirror the stable env vars SixM/skuza use. vodka ignores unknowns.
    cmd.env("LARP_SAFE_MODE", "0");
    cmd.env("LARP_HDR_REFRESH", "1");

    let child = cmd.spawn().map_err(LaunchError::Spawn)?;
    Ok(LaunchResult {
        pid:        child.id(),
        vodka_exe:  vodka_exe.display().to_string(),
        game_exe:   game_exe_path.display().to_string(),
        hook_copied,
        console:    console.into(),
    })
}

/// One-shot "does vodka actually run?" probe: invokes `vodka.exe config` which the README
/// documents as a cheap command that prints resolved data/cache paths and returns.
pub fn test_vodka(vodka_path: &str) -> Result<String, String> {
    let vodka_dir = PathBuf::from(vodka_path);
    let vodka_exe = vodka_dir.join("vodka.exe");
    if !vodka_exe.is_file() { return Err("vodka.exe not found".into()); }

    let out = std::process::Command::new(&vodka_exe)
        .current_dir(&vodka_dir)
        .arg("config")
        .stdout(std::process::Stdio::piped())
        .stderr(std::process::Stdio::piped())
        .output()
        .map_err(|e| format!("spawn failed: {e}"))?;

    let stdout = String::from_utf8_lossy(&out.stdout);
    let stderr = String::from_utf8_lossy(&out.stderr);
    if !out.status.success() {
        return Err(format!("exit {}: {}{}", out.status.code().unwrap_or(-1), stdout, stderr));
    }
    Ok(stdout.to_string())
}
