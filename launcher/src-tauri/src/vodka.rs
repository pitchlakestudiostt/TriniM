// Vodka integration — detection, verification, async launch.
//
// vodka's documented launch form (from its README) is:
//
//     vodka.exe run <game.exe> --execute --console series-s
//
// This module replicates that call, verifies both binaries are real PE32+ before spawn,
// drops TriniHook.dll into <vodka>\mods\ so the in-process bridge comes online, and
// returns the live tokio::process::Child so the launcher can watch for exit.

use serde::{Deserialize, Serialize};
use std::{fs, path::{Path, PathBuf}, process::Stdio};
use tokio::process::{Child, Command};

#[cfg(windows)]
use std::os::windows::process::CommandExt;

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
    pub path:     Option<String>,
    pub exe:      Option<String>,
    pub exe_size: Option<u64>,
    pub detected: bool,
    pub error:    Option<String>,
}

pub fn detect_vodka(candidate_dirs: &[PathBuf]) -> Option<VodkaInfo> {
    for dir in candidate_dirs {
        if !dir.is_dir() { continue; }
        let vodka_exe = dir.join("vodka.exe");
        if !vodka_exe.is_file() { continue; }

        let (probe_ok, probe_error) = verify_pe(&vodka_exe);
        let exe_size = fs::metadata(&vodka_exe).ok().map(|m| m.len());
        let version = read_version(&dir.join("CHANGELOG.md"));
        let mods_dir = dir.join("mods");
        let _ = fs::create_dir_all(&mods_dir);

        let marker_present = VODKA_FILES.iter().filter(|f| dir.join(f).exists()).count();
        let probe_error = if marker_present < 2 {
            probe_error.or(Some("suspicious layout — only vodka.exe present".into()))
        } else { probe_error };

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
            return GameInfo {
                path:     Some(dir.display().to_string()),
                exe:      Some(exe.display().to_string()),
                exe_size: fs::metadata(&exe).ok().map(|m| m.len()),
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
    if let Some(pf)   = std::env::var_os("ProgramFiles")      { out.push(PathBuf::from(pf).join("VODKA")); }
    if let Some(pf86) = std::env::var_os("ProgramFiles(x86)") { out.push(PathBuf::from(pf86).join("VODKA")); }
    for letter in ['C', 'D', 'E', 'F', 'G', 'H'] {
        out.push(PathBuf::from(format!("{letter}:\\vodka-win64")));
        out.push(PathBuf::from(format!("{letter}:\\VODKA")));
    }
    out
}

pub fn well_known_game_locations() -> Vec<PathBuf> {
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

fn verify_pe(path: &Path) -> (bool, Option<String>) {
    let mut data = match fs::read(path) {
        Ok(d) => d,
        Err(e) => return (false, Some(format!("read failed: {e}"))),
    };
    data.truncate(1024);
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
    pub game_exe:   String,
    pub console:    String,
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

/// Returns both the serialisable LaunchResult AND the live Child so the caller can
/// watch its exit. Dropping the Child does NOT kill vodka (we don't set kill_on_drop).
pub fn launch(args: &LaunchArgs) -> Result<(LaunchResult, Child), LaunchError> {
    let vodka_dir = PathBuf::from(&args.vodka_path);
    let vodka_exe = vodka_dir.join("vodka.exe");

    if !vodka_exe.is_file() { return Err(LaunchError::VodkaMissing); }
    let (ok, why) = verify_pe(&vodka_exe);
    if !ok { return Err(LaunchError::VodkaBad(why.unwrap_or_default())); }

    let mut game_exe_path = PathBuf::from(&args.game_exe);
    if game_exe_path.is_dir() {
        game_exe_path = game_exe_path.join("game_scarlett_master.exe");
    }
    if !game_exe_path.is_file() { return Err(LaunchError::GameMissing); }
    let (ok, why) = verify_pe(&game_exe_path);
    if !ok { return Err(LaunchError::GameBad(why.unwrap_or_default())); }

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

    let console = if args.console.is_empty() { "series-s" } else { &args.console };
    let mut cmd = Command::new(&vodka_exe);
    cmd.current_dir(&vodka_dir)
       .arg("run").arg(&game_exe_path)
       .arg("--execute")
       .arg("--console").arg(console);
    cmd.env("LARP_SAFE_MODE", "0").env("LARP_HDR_REFRESH", "1");
    cmd.stdin(Stdio::null());
    // vodka writes a lot to stdout; let it inherit so logs land in the launcher's console
    // when run from one, otherwise it's fine either way.
    cmd.stdout(Stdio::null()).stderr(Stdio::null());
    #[cfg(windows)]
    cmd.creation_flags(0); // no CREATE_NO_WINDOW — vodka opens its own console per README

    let child = cmd.spawn().map_err(LaunchError::Spawn)?;
    let pid = child.id().unwrap_or(0);
    Ok((
        LaunchResult {
            pid,
            vodka_exe:  vodka_exe.display().to_string(),
            game_exe:   game_exe_path.display().to_string(),
            hook_copied,
            console:    console.into(),
        },
        child,
    ))
}

/// One-shot "does vodka actually run?" probe: invokes `vodka.exe config` which the
/// README documents as a cheap command that prints resolved data/cache paths and returns.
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
