//! Installs and updates a standalone Counter-Strike 1.6 with the pNextClient fork, and starts it.
//!
//! `--install --dir <folder>` downloads the stock steam_legacy game files and the fork's latest
//! release into the folder, printing progress lines for the setup wizard. Without arguments it
//! checks the fork's latest release, updates the folder it lives in, and starts the game; other
//! arguments are passed to the game. `--uninstall` removes the files this program installed and
//! leaves everything else in the folder.
//!
//! config.cfg belongs to the player: it is never written, replaced or removed here.
#![windows_subsystem = "windows"]

use sha2::{Digest, Sha256};
use std::collections::BTreeSet;
use std::fs::{self, File, OpenOptions};
use std::io::{self, BufReader, Read, Write};
use std::path::{Component, Path, PathBuf};
use std::process::Command;
use std::time::{Duration, Instant};

const REPOSITORY: &str = "https://github.com/keenplify/pNextClient";
// Stock Half-Life and Counter-Strike files of Steam's steam_legacy branch, without player files.
const BASE_PATH: &str = "/downloads/goldsrc/4d2d9fd798676fb40dfbaeb6ce056ff40c651bdd12f10a27f1c56a907d1786d1/HalfLife-CS16-steam_legacy.tar.zst";
const BASE_SHA256: &str = "4d2d9fd798676fb40dfbaeb6ce056ff40c651bdd12f10a27f1c56a907d1786d1";
const BASE_SIZE: u64 = 341_131_207;
const BASE_UNPACKED: u64 = 793_224_462;
const MIRRORS: [&str; 4] = [
    "https://16competitive.papamo.dev",
    "https://euw.16competitive.papamo.dev",
    "https://na.16competitive.papamo.dev",
    "https://sa.16competitive.papamo.dev",
];
const MAX_RELEASE_SIZE: u64 = 512 * 1024 * 1024;
const STATE: &str = "nextclient-setup.json";
const FILE_LIST: &str = "nextclient-setup-files.txt";
const DOWNLOADS: &str = ".nextclient-setup";

type Failure = Box<dyn std::error::Error>;
type Outcome<T> = Result<T, Failure>;

struct Release {
    tag: String,
    archive_sha256: String,
    archive_size: u64,
    client_mini_sha256: String,
}

fn agent(seconds: u64, redirects: u32) -> ureq::Agent {
    ureq::AgentBuilder::new()
        .timeout_connect(Duration::from_secs(seconds))
        .timeout_read(Duration::from_secs(seconds.max(20)))
        .redirects(redirects)
        .user_agent("nextclient-setup")
        .build()
}

fn is_hash(value: &str) -> bool {
    value.len() == 64 && value.bytes().all(|byte| matches!(byte, b'0'..=b'9' | b'a'..=b'f'))
}

fn hex(bytes: &[u8]) -> String {
    bytes.iter().map(|byte| format!("{byte:02x}")).collect()
}

/// The newest published release, read from GitHub's own redirect and the release's description.
fn latest_release(seconds: u64) -> Outcome<Release> {
    let response = agent(seconds, 0).get(&format!("{REPOSITORY}/releases/latest")).call()?;
    let location = response.header("location").ok_or("No published release.")?;
    let tag = location
        .strip_prefix(&format!("{REPOSITORY}/releases/tag/"))
        .ok_or("No published release.")?
        .to_string();
    let plain = |byte: u8| byte.is_ascii_alphanumeric() || byte == b'.' || byte == b'-';
    if tag.is_empty() || tag.len() > 64 || !tag.bytes().all(plain) {
        return Err("Unexpected release name.".into());
    }
    let url = format!("{REPOSITORY}/releases/download/{tag}/NextClient-{tag}.release.json");
    let mut text = String::new();
    agent(seconds, 5).get(&url).call()?.into_reader().take(4096).read_to_string(&mut text)?;
    let value: serde_json::Value = serde_json::from_str(&text)?;
    let field = |name: &str| value[name].as_str().unwrap_or_default().to_string();
    let release = Release {
        archive_sha256: field("archiveSha256"),
        archive_size: value["archiveSizeBytes"].as_u64().unwrap_or(0),
        client_mini_sha256: field("clientMiniSha256"),
        tag,
    };
    if field("tag") != release.tag
        || field("archiveName") != format!("NextClient-{}.zip", release.tag)
        || !is_hash(&release.archive_sha256)
        || !is_hash(&release.client_mini_sha256)
        || release.archive_size == 0
        || release.archive_size > MAX_RELEASE_SIZE
    {
        return Err("Invalid release description.".into());
    }
    Ok(release)
}

fn download(url: &str, path: &Path, size: u64, sha256: &str, progress: &mut dyn FnMut(u64)) -> Outcome<()> {
    let mut reader = agent(15, 5).get(url).call()?.into_reader().take(size + 1);
    let mut file = File::create(path)?;
    let mut hash = Sha256::new();
    let mut buffer = vec![0u8; 256 * 1024];
    let mut total = 0u64;
    loop {
        let count = reader.read(&mut buffer)?;
        if count == 0 {
            break;
        }
        total += count as u64;
        hash.update(&buffer[..count]);
        file.write_all(&buffer[..count])?;
        progress(total);
    }
    if total != size || hex(&hash.finalize()) != sha256 {
        drop(file);
        let _ = fs::remove_file(path);
        return Err("The download does not match the expected file.".into());
    }
    Ok(())
}

/// A path inside the game folder, or nothing for config.cfg. Anything that could leave the
/// folder is an error.
fn inside(name: &str) -> Outcome<Option<PathBuf>> {
    let name = name.strip_prefix("./").unwrap_or(name).trim_end_matches('/');
    let path = Path::new(name);
    if name.is_empty()
        || name.contains(['\\', ':'])
        || !path.components().all(|part| matches!(part, Component::Normal(_)))
    {
        return Err(format!("Unsafe archive entry: {name}").into());
    }
    let own = path.file_name().is_some_and(|file| file.eq_ignore_ascii_case("config.cfg"));
    Ok(if own { None } else { Some(path.to_path_buf()) })
}

fn record(root: &Path, written: &[String]) -> Outcome<()> {
    let mut list = OpenOptions::new().create(true).append(true).open(root.join(FILE_LIST))?;
    for path in written {
        writeln!(list, "{path}")?;
    }
    Ok(())
}

fn extract_base(archive: &Path, root: &Path, progress: &mut dyn FnMut(u64)) -> Outcome<()> {
    let mut decoder = zstd::stream::read::Decoder::new(BufReader::new(File::open(archive)?))?;
    decoder.window_log_max(27)?;
    let mut tar = tar::Archive::new(decoder);
    let mut written = Vec::new();
    let mut total = 0u64;
    for entry in tar.entries()? {
        let mut entry = entry?;
        let name = String::from_utf8(entry.path_bytes().into_owned())?;
        let Some(relative) = inside(&name)? else { continue };
        let target = root.join(&relative);
        let kind = entry.header().entry_type();
        if kind.is_dir() {
            fs::create_dir_all(&target)?;
        } else if kind.is_file() {
            if let Some(parent) = target.parent() {
                fs::create_dir_all(parent)?;
            }
            total += io::copy(&mut entry, &mut File::create(&target)?)?;
            if total > BASE_UNPACKED {
                return Err("The game archive is larger than expected.".into());
            }
            written.push(name.trim_start_matches("./").to_string());
            progress(total);
        } else {
            return Err(format!("Unsupported archive entry: {name}").into());
        }
    }
    record(root, &written)
}

/// Lay a release over the game folder. Settings the player may have changed stay as they are.
fn apply_release(archive: &Path, root: &Path, release: &Release) -> Outcome<()> {
    let mut zip = zip::ZipArchive::new(BufReader::new(File::open(archive)?))?;
    let mut hash = Sha256::new();
    io::copy(&mut zip.by_name("cstrike/cl_dlls/client_mini.dll")?, &mut hash)?;
    if hex(&hash.finalize()) != release.client_mini_sha256 {
        return Err("The release does not match its description.".into());
    }
    let mut written = Vec::new();
    for index in 0..zip.len() {
        let mut entry = zip.by_index(index)?;
        let name = entry.name().replace('\\', "/");
        if entry.is_dir() {
            continue;
        }
        let Some(relative) = inside(&name)? else { continue };
        let target = root.join(&relative);
        let lower = name.to_ascii_lowercase();
        let settings = lower.ends_with(".cfg") || lower == "setting_guard.ini";
        if settings && target.exists() && !lower.starts_with("platform/defaults/") {
            continue;
        }
        if let Some(parent) = target.parent() {
            fs::create_dir_all(parent)?;
        }
        let mut temporary = target.clone().into_os_string();
        temporary.push(".nextclient-update");
        io::copy(&mut entry, &mut File::create(&temporary)?)?;
        fs::rename(&temporary, &target)?;
        written.push(name);
    }
    record(root, &written)
}

fn installed_tag(root: &Path) -> Option<String> {
    let text = fs::read_to_string(root.join(STATE)).ok()?;
    let value: serde_json::Value = serde_json::from_str(&text).ok()?;
    value["tag"].as_str().map(str::to_string)
}

fn install_release(root: &Path, release: &Release, progress: &mut dyn FnMut(u64)) -> Outcome<()> {
    let downloads = root.join(DOWNLOADS);
    fs::create_dir_all(&downloads)?;
    let archive = downloads.join("release.zip");
    let url = format!("{REPOSITORY}/releases/download/{0}/NextClient-{0}.zip", release.tag);
    download(&url, &archive, release.archive_size, &release.archive_sha256, progress)?;
    apply_release(&archive, root, release)?;
    fs::write(
        root.join(STATE),
        serde_json::json!({ "tag": release.tag, "archiveSha256": release.archive_sha256 }).to_string(),
    )?;
    let _ = fs::remove_dir_all(&downloads);
    Ok(())
}

fn report(percent: u64, text: &str) {
    println!("P\t{}\t{text}", percent.min(100));
    let _ = io::stdout().flush();
}

fn megabytes(bytes: u64) -> u64 {
    bytes / (1024 * 1024)
}

fn install(root: &Path) -> Outcome<()> {
    fs::create_dir_all(root)?;
    if !root.join("hw.dll").is_file() || !root.join("cstrike").join("liblist.gam").is_file() {
        report(0, "Choosing a download server...");
        let mut mirrors: Vec<(Duration, &str)> = MIRRORS
            .iter()
            .map(|origin| {
                let started = Instant::now();
                let reachable = agent(4, 0).head(&format!("{origin}{BASE_PATH}")).call().is_ok();
                (if reachable { started.elapsed() } else { Duration::MAX }, *origin)
            })
            .collect();
        mirrors.sort();
        let downloads = root.join(DOWNLOADS);
        fs::create_dir_all(&downloads)?;
        let archive = downloads.join("game.tar.zst");
        let mut failure: Failure = "No download server is reachable.".into();
        let mut ready = false;
        for (_, origin) in mirrors.iter().filter(|(time, _)| *time != Duration::MAX) {
            let mut shown = u64::MAX;
            let result = download(&format!("{origin}{BASE_PATH}"), &archive, BASE_SIZE, BASE_SHA256, &mut |done| {
                let percent = done * 60 / BASE_SIZE;
                if percent != shown {
                    shown = percent;
                    report(percent, &format!("Downloading game files: {} of {} MB", megabytes(done), megabytes(BASE_SIZE)));
                }
            });
            match result {
                Ok(()) => {
                    ready = true;
                    break;
                }
                Err(error) => failure = error,
            }
        }
        if !ready {
            return Err(failure);
        }
        let mut shown = u64::MAX;
        extract_base(&archive, root, &mut |done| {
            let percent = 60 + done * 30 / BASE_UNPACKED;
            if percent != shown {
                shown = percent;
                report(percent, "Unpacking game files...");
            }
        })?;
        let _ = fs::remove_file(&archive);
    }
    report(90, "Checking the latest pNextClient release...");
    let release = latest_release(15)?;
    if installed_tag(root).as_deref() != Some(&release.tag) {
        let size = release.archive_size;
        install_release(root, &release, &mut |done| {
            report(90 + done * 9 / size, &format!("Downloading pNextClient {}...", release.tag))
        })?;
    }
    let _ = fs::remove_dir_all(root.join(DOWNLOADS));
    report(100, "Done.");
    Ok(())
}

#[link(name = "kernel32")]
extern "system" {
    fn AllocConsole() -> i32;
}

#[link(name = "user32")]
extern "system" {
    fn MessageBoxW(window: usize, text: *const u16, caption: *const u16, kind: u32) -> i32;
}

fn message(text: &str) {
    let wide = |value: &str| value.encode_utf16().chain([0]).collect::<Vec<u16>>();
    unsafe { MessageBoxW(0, wide(text).as_ptr(), wide("Counter-Strike").as_ptr(), 0x30) };
}

/// Bring the folder to the latest release before the game starts. Being offline, a release that
/// is still building, or a running game all mean: start what is installed.
fn update(root: &Path) -> Outcome<()> {
    let release = latest_release(4)?;
    if installed_tag(root).as_deref() == Some(&release.tag) {
        return Ok(());
    }
    // A running game keeps its files open; replacing them under it would break that session.
    OpenOptions::new().write(true).open(root.join("cstrike.exe"))?;
    unsafe { AllocConsole() };
    println!("Updating pNextClient to {}. The game starts when this is done.", release.tag);
    let size = release.archive_size;
    let mut shown = u64::MAX;
    install_release(root, &release, &mut |done| {
        let percent = done * 100 / size;
        if percent / 10 != shown {
            shown = percent / 10;
            println!("  {percent}%");
        }
    })
}

fn play(root: &Path, arguments: &[String]) -> Outcome<()> {
    let game = root.join("cstrike.exe");
    if !game.is_file() {
        return Err("The game files are missing. Run the Counter-Strike setup again.".into());
    }
    if let Err(error) = update(root) {
        let _ = fs::write(root.join("nextclient-setup.log"), format!("Update skipped: {error}\n"));
    }
    Command::new(game).args(arguments).current_dir(root).spawn()?;
    Ok(())
}

fn uninstall(root: &Path) -> Outcome<()> {
    let list = fs::read_to_string(root.join(FILE_LIST)).unwrap_or_default();
    let mut folders = BTreeSet::new();
    for line in list.lines() {
        let Ok(Some(relative)) = inside(line) else { continue };
        let _ = fs::remove_file(root.join(&relative));
        let mut folder = relative.parent();
        while let Some(path) = folder.filter(|path| !path.as_os_str().is_empty()) {
            folders.insert(path.to_path_buf());
            folder = path.parent();
        }
    }
    // Deepest first; a folder that still holds the player's files is not empty and stays.
    for folder in folders.iter().rev() {
        let _ = fs::remove_dir(root.join(folder));
    }
    for name in [STATE, FILE_LIST, "nextclient-setup.log"] {
        let _ = fs::remove_file(root.join(name));
    }
    let _ = fs::remove_dir_all(root.join(DOWNLOADS));
    Ok(())
}

fn main() {
    let arguments: Vec<String> = std::env::args().skip(1).collect();
    let own = std::env::current_exe().ok().and_then(|path| path.parent().map(Path::to_path_buf));
    let folder = |index: usize| match arguments.get(index).map(String::as_str) {
        Some("--dir") => arguments.get(index + 1).map(PathBuf::from),
        _ => own.clone(),
    };
    let mode = arguments.first().map(String::as_str);
    let result = match mode {
        Some("--install") => folder(1).ok_or("No folder.".into()).and_then(|root| install(&root)),
        Some("--uninstall") => folder(1).ok_or("No folder.".into()).and_then(|root| uninstall(&root)),
        _ => own.clone().ok_or("No folder.".into()).and_then(|root| play(&root, &arguments)),
    };
    if let Err(error) = result {
        match mode {
            Some("--install") | Some("--uninstall") => println!("E\t{error}"),
            _ => message(&error.to_string()),
        }
        std::process::exit(1);
    }
}
