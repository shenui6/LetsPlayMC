#![cfg_attr(all(windows, not(debug_assertions)), windows_subsystem = "windows")]

mod updater;

use serde::{Deserialize, Serialize};
use std::collections::{HashMap, HashSet};
use std::fs::{self, File};
use std::io::{BufRead, BufReader, Read, Write};
use std::net::{TcpListener, TcpStream, ToSocketAddrs};
use std::path::{Path, PathBuf};
use std::process::{Child, Command, Stdio};
use std::sync::Mutex;
use std::time::{Duration, Instant};
use sysinfo::{Disks, Networks, System};
use tauri::{AppHandle, Manager, State};
use walkdir::WalkDir;
use zip::ZipArchive;

const VERSION: &str = "0.2.0";

#[derive(Clone, Serialize, Deserialize, Default)]
#[serde(default)]
struct Server {
    id: String,
    name: String,
    core: String,
    version: String,
    port: u16,
    status: String,
    created_at: String,
    players: u16,
    max_players: u16,
    motd: String,
    directory: String,
    jar_name: String,
    java_path: String,
    memory_mb: u32,
    online_mode: bool,
    eula_accepted: bool,
}

#[derive(Clone, Serialize, Deserialize)]
struct SystemSnapshot {
    cpu_percent: f32,
    cpu_cores: usize,
    memory_percent: f32,
    memory_used_mib: u64,
    memory_total_mib: u64,
    disk_read_mib: f32,
    disk_write_mib: f32,
    network_up_mib: f32,
    network_down_mib: f32,
}

#[derive(Clone, Serialize, Deserialize)]
struct JavaRuntime {
    path: String,
    version: String,
    vendor: String,
    architecture: String,
    source: String,
    major: u32,
    is_64_bit: bool,
}

#[derive(Clone, Serialize)]
struct ModInfo {
    path: String,
    file_name: String,
    name: String,
    description: String,
    id: String,
    version: String,
    loader: String,
    side: String,
    reason: String,
    dependencies: Vec<String>,
    minimum_java: u32,
    can_import: bool,
}

#[derive(Clone, Serialize)]
struct ServerQueryResult {
    online: bool,
    motd: String,
    version: String,
    software: String,
    online_players: u16,
    max_players: u16,
    players: Vec<String>,
    error: String,
}

struct Runtime {
    system: Mutex<System>,
    disks: Mutex<Disks>,
    last_network: Mutex<(u64, u64)>,
    last_disk_sample: Mutex<Instant>,
    processes: Mutex<HashMap<String, Child>>,
    logs: Mutex<HashMap<String, String>>,
    commands: Mutex<HashMap<String, Vec<String>>>,
}

fn data_path(app: &AppHandle) -> PathBuf {
    app.path()
        .app_data_dir()
        .unwrap_or_else(|_| PathBuf::from("."))
        .join("servers.json")
}

fn default_servers() -> Vec<Server> {
    vec![Server {
        id: "server-1".into(),
        name: "服务器 1".into(),
        core: "Fabric".into(),
        version: "1.21.4".into(),
        port: 25565,
        status: "已停止".into(),
        created_at: "2026-12-12".into(),
        players: 0,
        max_players: 20,
        motd: "一个由 LetsPlayMC 管理的服务器".into(),
        directory: String::new(),
        jar_name: String::new(),
        java_path: String::new(),
        memory_mb: 4096,
        online_mode: true,
        eula_accepted: false,
    }]
}

fn load_servers(app: &AppHandle) -> Vec<Server> {
    fs::read_to_string(data_path(app))
        .ok()
        .and_then(|s| serde_json::from_str(&s).ok())
        .unwrap_or_else(default_servers)
}

fn save_servers_file(app: &AppHandle, servers: &[Server]) -> Result<(), String> {
    let path = data_path(app);
    if let Some(parent) = path.parent() {
        fs::create_dir_all(parent).map_err(|e| e.to_string())?;
    }
    let temp = path.with_extension("json.tmp");
    fs::write(
        &temp,
        serde_json::to_vec_pretty(servers).map_err(|e| e.to_string())?,
    )
    .map_err(|e| e.to_string())?;
    fs::rename(temp, path).map_err(|e| e.to_string())
}

#[tauri::command]
fn app_info(app: AppHandle) -> serde_json::Value {
    serde_json::json!({
        "version": app.package_info().version.to_string(),
        "origin": if option_env!("GITHUB_REPOSITORY") == Some("shenui6/LetsPlayMC") { "官方构建" } else { "非官方构建" },
        "author": "shenshui6",
        "platform": std::env::consts::OS,
        "architecture": std::env::consts::ARCH
    })
}

#[tauri::command]
fn list_servers(app: AppHandle, state: State<Runtime>) -> Vec<Server> {
    let mut servers = load_servers(&app);
    let mut processes = state.processes.lock().unwrap();
    let mut finished = Vec::new();
    for (id, child) in processes.iter_mut() {
        if child.try_wait().ok().flatten().is_some() {
            finished.push(id.clone());
        }
    }
    for id in finished {
        processes.remove(&id);
    }
    let running: HashSet<String> = processes.keys().cloned().collect();
    for server in &mut servers {
        server.status = if running.contains(&server.id) {
            "运行中"
        } else {
            "已停止"
        }
        .into();
    }
    servers
}

#[tauri::command]
fn save_servers(app: AppHandle, servers: Vec<Server>) -> Result<(), String> {
    save_servers_file(&app, &servers)
}

fn background_command(program: impl AsRef<std::ffi::OsStr>) -> Command {
    #[cfg(windows)]
    {
        use std::os::windows::process::CommandExt;
        const CREATE_NO_WINDOW: u32 = 0x0800_0000;
        let mut command = Command::new(program);
        command.creation_flags(CREATE_NO_WINDOW);
        command
    }
    #[cfg(not(windows))]
    {
        Command::new(program)
    }
}

fn find_owner(port: u16) -> Option<String> {
    let output = if cfg!(windows) {
        background_command("netstat")
            .args(["-ano", "-p", "tcp"])
            .output()
            .ok()?
    } else {
        background_command("sh")
            .args(["-c", "netstat -ltnp 2>/dev/null || ss -ltnp"])
            .output()
            .ok()?
    };
    let text = String::from_utf8_lossy(&output.stdout);
    let needle = format!(":{port}");
    for line in text.lines() {
        if !line.contains(&needle) || !(line.contains("LISTEN") || line.contains("LISTENING")) {
            continue;
        }
        let pid = line
            .split_whitespace()
            .last()
            .and_then(|v| v.split('/').next());
        if let Some(pid) = pid {
            if cfg!(windows) {
                let name = background_command("tasklist")
                    .args(["/FI", &format!("PID eq {pid}"), "/FO", "CSV", "/NH"])
                    .output()
                    .ok()?;
                let value = String::from_utf8_lossy(&name.stdout);
                let process = value
                    .split(',')
                    .next()
                    .unwrap_or("")
                    .trim_matches('"')
                    .trim();
                if !process.is_empty() {
                    return Some(format!("{process} (PID {pid})"));
                }
            } else {
                let name = background_command("ps")
                    .args(["-p", pid, "-o", "comm="])
                    .output()
                    .ok()?;
                let process = String::from_utf8_lossy(&name.stdout).trim().to_string();
                if !process.is_empty() {
                    return Some(format!("{process} (PID {pid})"));
                }
            }
            return Some(format!("进程 PID {pid}"));
        }
    }
    None
}

#[tauri::command]
fn port_status(port: u16) -> serde_json::Value {
    match TcpListener::bind(("127.0.0.1", port)) {
        Ok(listener) => {
            drop(listener);
            serde_json::json!({"available": true, "message": "端口可被使用", "owner": null})
        }
        Err(_) => {
            let owner = find_owner(port);
            let message = owner
                .as_ref()
                .map(|x| format!("端口已被 {x} 占用"))
                .unwrap_or_else(|| "端口已被占用".into());
            serde_json::json!({"available": false, "message": message, "owner": owner})
        }
    }
}

#[tauri::command]
fn system_snapshot(state: State<Runtime>) -> SystemSnapshot {
    let mut sys = state.system.lock().unwrap();
    sys.refresh_cpu_usage();
    sys.refresh_memory();
    let total = sys.total_memory();
    let used = sys.used_memory();
    let networks = Networks::new_with_refreshed_list();
    let (up, down) = networks.values().fold((0u64, 0u64), |(u, d), n| {
        (u + n.transmitted(), d + n.received())
    });
    let mut last = state.last_network.lock().unwrap();
    let diff_up = up.saturating_sub(last.0);
    let diff_down = down.saturating_sub(last.1);
    *last = (up, down);
    let mut disks = state.disks.lock().unwrap();
    disks.refresh(true);
    let (disk_read, disk_write) = disks.iter().fold((0u64, 0u64), |(read, write), disk| {
        let usage = disk.usage();
        (
            read.saturating_add(usage.read_bytes),
            write.saturating_add(usage.written_bytes),
        )
    });
    let mut disk_sample = state.last_disk_sample.lock().unwrap();
    let elapsed = disk_sample.elapsed().as_secs_f32().max(0.1);
    *disk_sample = Instant::now();
    SystemSnapshot {
        cpu_percent: sys.global_cpu_usage(),
        cpu_cores: sys.cpus().len(),
        memory_percent: if total == 0 {
            0.0
        } else {
            used as f32 * 100.0 / total as f32
        },
        memory_used_mib: used / 1024 / 1024,
        memory_total_mib: total / 1024 / 1024,
        disk_read_mib: disk_read as f32 / 1024.0 / 1024.0 / elapsed,
        disk_write_mib: disk_write as f32 / 1024.0 / 1024.0 / elapsed,
        network_up_mib: diff_up as f32 / 1024.0 / 1024.0,
        network_down_mib: diff_down as f32 / 1024.0 / 1024.0,
    }
}

fn java_candidates() -> Vec<(PathBuf, String)> {
    let mut candidates = Vec::new();
    if let Ok(home) = std::env::var("JAVA_HOME") {
        let path =
            PathBuf::from(home)
                .join("bin")
                .join(if cfg!(windows) { "java.exe" } else { "java" });
        candidates.push((path, "JAVA_HOME".into()));
    }
    let locator = if cfg!(windows) { "where" } else { "which" };
    if let Ok(output) = background_command(locator).arg("java").output() {
        for line in String::from_utf8_lossy(&output.stdout).lines() {
            if !line.trim().is_empty() {
                candidates.push((PathBuf::from(line.trim()), "PATH".into()));
            }
        }
    }
    let roots = if cfg!(windows) {
        vec![
            std::env::var_os("ProgramFiles")
                .map(PathBuf::from)
                .unwrap_or_default()
                .join("Java"),
            std::env::var_os("ProgramFiles")
                .map(PathBuf::from)
                .unwrap_or_default()
                .join("Eclipse Adoptium"),
            std::env::var_os("LOCALAPPDATA")
                .map(PathBuf::from)
                .unwrap_or_default()
                .join("Programs\\Eclipse Adoptium"),
        ]
    } else {
        vec![
            PathBuf::from("/usr/lib/jvm"),
            PathBuf::from("/Library/Java/JavaVirtualMachines"),
        ]
    };
    for root in roots {
        if root.is_dir() {
            for entry in WalkDir::new(root)
                .max_depth(5)
                .into_iter()
                .filter_map(Result::ok)
            {
                if entry.file_type().is_file()
                    && entry
                        .file_name()
                        .to_string_lossy()
                        .eq_ignore_ascii_case(if cfg!(windows) { "java.exe" } else { "java" })
                {
                    candidates.push((entry.path().to_path_buf(), "自动扫描".into()));
                }
            }
        }
    }
    let mut seen = HashSet::new();
    candidates.retain(|(path, _)| seen.insert(path.to_string_lossy().to_lowercase()));
    candidates
}

fn inspect_java(path: &Path, source: &str) -> Option<JavaRuntime> {
    let output = background_command(path)
        .args(["-XshowSettings:properties", "-version"])
        .output()
        .ok()?;
    let text = format!(
        "{}\n{}",
        String::from_utf8_lossy(&output.stderr),
        String::from_utf8_lossy(&output.stdout)
    );
    let version = text
        .lines()
        .find_map(|line| {
            let lower = line.to_lowercase();
            if lower.contains("version") && lower.contains('"') {
                let start = line.find('"')? + 1;
                let end = line[start..].find('"')? + start;
                Some(line[start..end].to_string())
            } else {
                None
            }
        })
        .unwrap_or_default();
    if version.is_empty() {
        return None;
    }
    let major = if version.starts_with("1.") {
        version
            .split('.')
            .nth(1)
            .and_then(|x| x.parse().ok())
            .unwrap_or(0)
    } else {
        version
            .split('.')
            .next()
            .and_then(|x| x.parse().ok())
            .unwrap_or(0)
    };
    let vendor = text
        .lines()
        .find_map(|line| line.strip_prefix("    java.vendor = "))
        .unwrap_or("未知厂商")
        .trim()
        .to_string();
    let architecture = text
        .lines()
        .find_map(|line| line.strip_prefix("    os.arch = "))
        .unwrap_or("未知架构")
        .trim()
        .to_string();
    let is_64_bit = text
        .lines()
        .any(|line| line.contains("sun.arch.data.model = 64"))
        || architecture.contains("64")
        || architecture.contains("amd64")
        || architecture.contains("aarch64");
    Some(JavaRuntime {
        path: path.to_string_lossy().to_string(),
        version,
        vendor,
        architecture,
        source: source.into(),
        major,
        is_64_bit,
    })
}

#[tauri::command]
fn java_discover() -> Vec<JavaRuntime> {
    java_candidates()
        .into_iter()
        .filter_map(|(path, source)| inspect_java(&path, &source))
        .collect()
}

#[tauri::command]
fn recommend_java(
    runtimes: Vec<JavaRuntime>,
    game_version: String,
    core: String,
    minimum_java: Option<u32>,
) -> Option<JavaRuntime> {
    let required = minimum_java.unwrap_or_else(|| {
        let nums: Vec<u32> = game_version
            .split('.')
            .filter_map(|x| x.parse().ok())
            .collect();
        if nums.first().copied().unwrap_or(1) > 1 || nums.get(1).copied().unwrap_or(16) >= 21 {
            21
        } else if nums.get(1).copied().unwrap_or(16) >= 17 || core.eq_ignore_ascii_case("neoforge")
        {
            17
        } else {
            8
        }
    });
    runtimes
        .into_iter()
        .filter(|j| j.major >= required && j.is_64_bit)
        .min_by_key(|j| j.major)
}

#[tauri::command]
fn auto_config(
    snapshot: SystemSnapshot,
    core: String,
    version: String,
    mod_count: u32,
) -> serde_json::Value {
    let modded = matches!(
        core.to_lowercase().as_str(),
        "forge" | "neoforge" | "fabric"
    );
    let base = if version.starts_with("1.21") {
        3072
    } else {
        2048
    };
    let desired =
        base + if matches!(core.to_lowercase().as_str(), "forge" | "neoforge") {
            1024
        } else {
            0
        } + mod_count * 40;
    let reserve = (snapshot.memory_total_mib / 4).max(1536);
    let available_budget = snapshot
        .memory_total_mib
        .saturating_sub(reserve)
        .min(snapshot.memory_total_mib * 60 / 100);
    let memory_mb = (desired as u64).min(available_budget).max(512) / 256 * 256;
    let max_players = ((snapshot.cpu_cores as u32 * 3)
        .min((memory_mb as u32) / if modded { 384 } else { 192 }))
    .clamp(2, 40);
    let view_distance = if snapshot.cpu_cores <= 4 || memory_mb < 2048 {
        6
    } else if snapshot.cpu_cores <= 8 || memory_mb < 4096 {
        8
    } else {
        10
    };
    serde_json::json!({"memory_mb": memory_mb, "max_players": max_players, "view_distance": view_distance, "simulation_distance": view_distance.min(6), "constrained": memory_mb < desired as u64})
}

fn read_zip_text(archive: &mut ZipArchive<File>, names: &[&str]) -> Option<String> {
    for wanted in names {
        for i in 0..archive.len() {
            let mut file = archive.by_index(i).ok()?;
            if file.name().eq_ignore_ascii_case(wanted) || file.name().ends_with(wanted) {
                let mut text = String::new();
                file.read_to_string(&mut text).ok()?;
                return Some(text);
            }
        }
    }
    None
}

fn json_string(value: &serde_json::Value, keys: &[&str]) -> String {
    keys.iter()
        .find_map(|key| value.get(*key).and_then(|v| v.as_str()).map(str::to_string))
        .unwrap_or_default()
}

fn scan_mod_file(path: &Path) -> ModInfo {
    let file_name = path
        .file_name()
        .unwrap_or_default()
        .to_string_lossy()
        .to_string();
    let mut result = ModInfo {
        path: path.to_string_lossy().to_string(),
        file_name: file_name.clone(),
        name: file_name.trim_end_matches(".jar").into(),
        description: String::new(),
        id: String::new(),
        version: String::new(),
        loader: String::new(),
        side: "未知".into(),
        reason: "未发现标准元数据，等待确认".into(),
        dependencies: Vec::new(),
        minimum_java: 8,
        can_import: false,
    };
    let file = match File::open(path) {
        Ok(x) => x,
        Err(e) => {
            result.reason = format!("无法读取 JAR：{e}");
            return result;
        }
    };
    let mut archive = match ZipArchive::new(file) {
        Ok(x) => x,
        Err(e) => {
            result.reason = format!("不是有效的 JAR：{e}");
            return result;
        }
    };
    if let Some(text) = read_zip_text(&mut archive, &["fabric.mod.json"]) {
        if let Ok(json) = serde_json::from_str::<serde_json::Value>(&text) {
            result.loader = "Fabric".into();
            result.id = json_string(&json, &["id"]);
            result.name = json_string(&json, &["name", "id"]).if_empty_then(&result.name);
            result.description = json_string(&json, &["description"]);
            result.version = json
                .get("version")
                .and_then(|v| v.as_str())
                .unwrap_or("")
                .into();
            let env = json
                .get("environment")
                .and_then(|v| v.as_str())
                .unwrap_or("*");
            result.side = if env == "client" {
                "客户端"
            } else if env == "server" {
                "服务端"
            } else {
                "通用"
            }
            .into();
            result.can_import = env != "client";
            result.reason = if result.can_import {
                "Fabric 元数据声明可在服务端运行"
            } else {
                "Fabric 元数据声明仅客户端"
            }
            .into();
            if let Some(deps) = json.get("depends").and_then(|v| v.as_object()) {
                result.dependencies = deps.keys().cloned().collect();
            }
        }
    } else if let Some(text) = read_zip_text(&mut archive, &["META-INF/mods.toml", "mcmod.info"]) {
        result.loader = if text.contains("neoforge") || text.contains("NeoForge") {
            "NeoForge".into()
        } else {
            "Forge".into()
        };
        result.id = text
            .lines()
            .find_map(|line| {
                line.split_once("modId").and_then(|(_, v)| {
                    Some(
                        v.trim_matches(|c: char| c == '=' || c == '"' || c.is_whitespace())
                            .to_string(),
                    )
                })
            })
            .unwrap_or_default();
        result.name = result.id.clone().if_empty_then(&result.name);
        result.version = text
            .lines()
            .find_map(|line| {
                line.split_once("version").and_then(|(_, v)| {
                    Some(
                        v.trim_matches(|c: char| c == '=' || c == '"' || c.is_whitespace())
                            .to_string(),
                    )
                })
            })
            .unwrap_or_default();
        result.side = if text.contains("clientSideOnly=true") {
            "客户端".into()
        } else {
            "通用".into()
        };
        result.can_import = result.side != "客户端";
        result.reason = if result.can_import {
            "Forge/NeoForge 元数据声明可导入，仍需检查依赖"
        } else {
            "Forge 元数据声明仅客户端"
        }
        .into();
    } else if let Some(text) = read_zip_text(&mut archive, &["plugin.yml", "bungee.yml"]) {
        result.loader = "Bukkit 插件".into();
        result.id = text
            .lines()
            .find_map(|line| line.strip_prefix("name:").map(|v| v.trim().to_string()))
            .unwrap_or_default();
        result.name = if result.id.is_empty() {
            result.name.clone()
        } else {
            result.id.clone()
        };
        result.version = text
            .lines()
            .find_map(|line| line.strip_prefix("version:").map(|v| v.trim().to_string()))
            .unwrap_or_default();
        result.description = text
            .lines()
            .find_map(|line| {
                line.strip_prefix("description:")
                    .map(|v| v.trim().to_string())
            })
            .unwrap_or_default();
        result.side = "插件".into();
        result.can_import = true;
        result.reason = "发现 plugin.yml，可用于 Bukkit/Paper/Spigot 系核心".into();
    }
    result
}

trait IfEmpty {
    fn if_empty_then(self, fallback: &str) -> String;
}
impl IfEmpty for String {
    fn if_empty_then(self, fallback: &str) -> String {
        if self.is_empty() {
            fallback.into()
        } else {
            self
        }
    }
}

#[tauri::command]
fn scan_mods(paths: Vec<String>) -> Vec<ModInfo> {
    let mut files = Vec::new();
    for value in paths {
        let path = PathBuf::from(value);
        if path.is_file() {
            files.push(path);
        } else if path.is_dir() {
            for entry in WalkDir::new(path).into_iter().filter_map(Result::ok) {
                if entry.file_type().is_file()
                    && entry
                        .path()
                        .extension()
                        .is_some_and(|x| x.eq_ignore_ascii_case("jar"))
                {
                    files.push(entry.path().to_path_buf());
                }
            }
        }
    }
    files.into_iter().map(|path| scan_mod_file(&path)).collect()
}

fn read_varint(stream: &mut TcpStream) -> std::io::Result<i32> {
    let mut value = 0;
    let mut shift = 0;
    loop {
        let mut byte = [0u8; 1];
        stream.read_exact(&mut byte)?;
        value |= ((byte[0] & 0x7f) as i32) << shift;
        if byte[0] & 0x80 == 0 {
            return Ok(value);
        }
        shift += 7;
        if shift > 35 {
            return Err(std::io::Error::new(
                std::io::ErrorKind::InvalidData,
                "VarInt too long",
            ));
        }
    }
}
fn write_varint(mut value: i32, out: &mut Vec<u8>) {
    while (value & !0x7f) != 0 {
        out.push(((value & 0x7f) | 0x80) as u8);
        value >>= 7;
    }
    out.push(value as u8);
}
fn write_string(value: &str, out: &mut Vec<u8>) {
    write_varint(value.len() as i32, out);
    out.extend_from_slice(value.as_bytes());
}
fn packet(body: Vec<u8>) -> Vec<u8> {
    let mut result = Vec::new();
    write_varint(body.len() as i32, &mut result);
    result.extend(body);
    result
}
fn chat_text(value: &serde_json::Value) -> String {
    if let Some(text) = value.as_str() {
        return text.into();
    }
    if let Some(obj) = value.as_object() {
        let mut out = obj
            .get("text")
            .and_then(|x| x.as_str())
            .unwrap_or("")
            .to_string();
        if let Some(extra) = obj.get("extra").and_then(|x| x.as_array()) {
            for part in extra {
                out.push_str(&chat_text(part));
            }
        }
        return out;
    }
    String::new()
}

#[tauri::command]
fn server_query(host: String, port: u16) -> ServerQueryResult {
    let mut result = ServerQueryResult {
        online: false,
        motd: String::new(),
        version: String::new(),
        software: String::new(),
        online_players: 0,
        max_players: 0,
        players: Vec::new(),
        error: String::new(),
    };
    let address = match (host.as_str(), port)
        .to_socket_addrs()
        .ok()
        .and_then(|mut addresses| addresses.next())
    {
        Some(address) => address,
        None => {
            result.error = "无效的服务器地址".into();
            return result;
        }
    };
    let mut stream = match TcpStream::connect_timeout(&address, Duration::from_secs(3)) {
        Ok(x) => x,
        Err(e) => {
            result.error = format!("无法连接服务器：{e}");
            return result;
        }
    };
    let _ = stream.set_read_timeout(Some(Duration::from_secs(3)));
    let mut handshake = Vec::new();
    write_varint(0, &mut handshake);
    write_varint(767, &mut handshake);
    write_string(&host, &mut handshake);
    handshake.extend_from_slice(&port.to_be_bytes());
    write_varint(1, &mut handshake);
    if stream.write_all(&packet(handshake)).is_err() || stream.write_all(&packet(vec![0])).is_err()
    {
        result.error = "发送状态请求失败".into();
        return result;
    }
    let _length = match read_varint(&mut stream) {
        Ok(x) => x,
        Err(e) => {
            result.error = format!("读取状态失败：{e}");
            return result;
        }
    };
    let packet_id = match read_varint(&mut stream) {
        Ok(x) => x,
        Err(e) => {
            result.error = format!("读取状态包失败：{e}");
            return result;
        }
    };
    if packet_id != 0 {
        result.error = "服务端返回了未知状态包".into();
        return result;
    }
    let string_len = match read_varint(&mut stream) {
        Ok(x) if x > 0 && x < 4_000_000 => x as usize,
        _ => {
            result.error = "状态 JSON 长度无效".into();
            return result;
        }
    };
    let mut data = vec![0; string_len];
    if stream.read_exact(&mut data).is_err() {
        result.error = "状态 JSON 不完整".into();
        return result;
    }
    let json: serde_json::Value = match serde_json::from_slice(&data) {
        Ok(x) => x,
        Err(e) => {
            result.error = format!("状态 JSON 无效：{e}");
            return result;
        }
    };
    result.online = true;
    result.motd = chat_text(json.get("description").unwrap_or(&serde_json::Value::Null));
    result.version = json
        .pointer("/version/name")
        .and_then(|x| x.as_str())
        .unwrap_or("")
        .into();
    result.online_players = json
        .pointer("/players/online")
        .and_then(|x| x.as_u64())
        .unwrap_or(0) as u16;
    result.max_players = json
        .pointer("/players/max")
        .and_then(|x| x.as_u64())
        .unwrap_or(0) as u16;
    result.players = json
        .pointer("/players/sample")
        .and_then(|x| x.as_array())
        .map(|xs| {
            xs.iter()
                .filter_map(|x| x.get("name").and_then(|n| n.as_str()).map(str::to_string))
                .collect()
        })
        .unwrap_or_default();
    result.software = result.version.clone();
    result
}

fn server_dir(app: &AppHandle, server: &Server) -> PathBuf {
    if !server.directory.trim().is_empty() {
        PathBuf::from(&server.directory)
    } else {
        app.path()
            .app_data_dir()
            .unwrap_or_else(|_| PathBuf::from("."))
            .join("servers")
            .join(&server.id)
    }
}
fn choose_jar(dir: &Path, preferred: &str) -> Option<PathBuf> {
    if !preferred.is_empty() && dir.join(preferred).is_file() {
        return Some(dir.join(preferred));
    }
    let preferred_names = ["server.jar", "fabric-server-launch.jar"];
    for name in preferred_names {
        if dir.join(name).is_file() {
            return Some(dir.join(name));
        }
    }
    fs::read_dir(dir)
        .ok()?
        .filter_map(Result::ok)
        .map(|e| e.path())
        .find(|p| p.extension().is_some_and(|x| x.eq_ignore_ascii_case("jar")))
}
fn append_log(state: &Runtime, id: &str, line: &str) {
    let mut logs = state.logs.lock().unwrap();
    let entry = logs.entry(id.to_string()).or_default();
    entry.push_str(line);
    entry.push('\n');
    if entry.len() > 500_000 {
        let keep = entry.len() - 450_000;
        entry.drain(..keep);
    }
}

#[tauri::command]
fn server_start(app: AppHandle, state: State<Runtime>, id: String) -> Result<String, String> {
    if state.processes.lock().unwrap().contains_key(&id) {
        return Ok("服务器已经在运行".into());
    }
    let server = load_servers(&app)
        .into_iter()
        .find(|x| x.id == id)
        .ok_or("找不到服务器")?;
    let dir = server_dir(&app, &server);
    fs::create_dir_all(&dir).map_err(|e| format!("无法创建服务端目录：{e}"))?;
    let jar = choose_jar(&dir, &server.jar_name)
        .ok_or_else(|| format!("{}/ 中没有找到服务端 JAR，请先放入核心文件", dir.display()))?;
    if server.eula_accepted {
        fs::write(
            dir.join("eula.txt"),
            "# Generated by LetsPlayMC\neula=true\n",
        )
        .map_err(|e| e.to_string())?;
    }
    let java = if server.java_path.trim().is_empty() {
        "java".to_string()
    } else {
        server.java_path.clone()
    };
    let memory = server.memory_mb.max(512);
    let mut command = background_command(java);
    command
        .current_dir(&dir)
        .args([
            format!("-Xms{}M", (memory / 2).max(256)),
            format!("-Xmx{}M", memory),
            "-jar".into(),
            jar.to_string_lossy().to_string(),
            "nogui".into(),
        ])
        .stdin(Stdio::piped())
        .stdout(Stdio::piped())
        .stderr(Stdio::piped());
    let mut child = command
        .spawn()
        .map_err(|e| format!("启动服务端失败：{e}"))?;
    let stdout = child.stdout.take();
    let stderr = child.stderr.take();
    append_log(
        &state,
        &id,
        &format!("[LetsPlayMC] 启动核心：{}", jar.display()),
    );
    state.processes.lock().unwrap().insert(id.clone(), child);
    if let Some(output) = stdout {
        let app2 = app.clone();
        let id2 = id.clone();
        std::thread::spawn(move || {
            for line in BufReader::new(output).lines().map_while(Result::ok) {
                let state = app2.state::<Runtime>();
                append_log(&state, &id2, &line);
            }
        });
    }
    if let Some(output) = stderr {
        let app2 = app.clone();
        let id2 = id.clone();
        std::thread::spawn(move || {
            for line in BufReader::new(output).lines().map_while(Result::ok) {
                let state = app2.state::<Runtime>();
                append_log(&state, &id2, &line);
            }
        });
    }
    Ok(format!("已启动 {}", server.name))
}

#[tauri::command]
fn server_stop(state: State<Runtime>, id: String) -> Result<String, String> {
    let mut processes = state.processes.lock().unwrap();
    let child = processes.get_mut(&id).ok_or("服务器当前没有运行")?;
    if let Some(stdin) = child.stdin.as_mut() {
        let _ = stdin.write_all(b"stop\n");
        let _ = stdin.flush();
    }
    std::thread::sleep(Duration::from_millis(500));
    if child.try_wait().ok().flatten().is_none() {
        let _ = child.kill();
    }
    processes.remove(&id);
    append_log(&state, &id, "[LetsPlayMC] 服务器已停止");
    Ok("服务器已停止".into())
}

#[tauri::command]
fn server_command(state: State<Runtime>, id: String, command: String) -> Result<(), String> {
    let mut processes = state.processes.lock().unwrap();
    let child = processes.get_mut(&id).ok_or("服务器当前没有运行")?;
    let stdin = child.stdin.as_mut().ok_or("服务器输入流不可用")?;
    stdin
        .write_all(format!("{}\n", command.trim()).as_bytes())
        .map_err(|e| e.to_string())?;
    stdin.flush().map_err(|e| e.to_string())
}

#[tauri::command]
fn server_logs(state: State<Runtime>, id: String) -> String {
    state
        .logs
        .lock()
        .unwrap()
        .get(&id)
        .cloned()
        .unwrap_or_default()
}

#[tauri::command]
fn server_commands(state: State<Runtime>, id: String) -> Vec<String> {
    let mut commands = state
        .commands
        .lock()
        .unwrap()
        .get(&id)
        .cloned()
        .unwrap_or_default();
    if commands.is_empty() {
        let logs = state
            .logs
            .lock()
            .unwrap()
            .get(&id)
            .cloned()
            .unwrap_or_default();
        for token in logs.split_whitespace() {
            let token = token
                .trim_matches(|c: char| !c.is_ascii_alphanumeric() && c != '/')
                .trim_start_matches('/');
            if token.len() > 1 && token.len() < 32 && !commands.contains(&token.to_string()) {
                commands.push(token.to_string());
            }
        }
    }
    commands
}

#[tauri::command]
async fn download_modrinth(
    app: AppHandle,
    project_id: String,
    game_version: String,
    loader: String,
) -> Result<String, String> {
    if project_id.trim().is_empty() {
        return Err("资源没有可用的 Modrinth 项目编号".into());
    }
    let client = reqwest::Client::builder()
        .user_agent(format!("LetsPlayMC/{VERSION} (shenshui6)"))
        .build()
        .map_err(|e| e.to_string())?;
    let versions_url = format!(
        "https://api.modrinth.com/v2/project/{}/version",
        project_id.trim()
    );
    let versions = client
        .get(versions_url)
        .send()
        .await
        .map_err(|e| format!("获取资源版本失败：{e}"))?
        .error_for_status()
        .map_err(|e| e.to_string())?
        .json::<Vec<serde_json::Value>>()
        .await
        .map_err(|e| format!("解析资源版本失败：{e}"))?;
    let loader = loader.to_lowercase();
    let selected = versions
        .into_iter()
        .find(|version| {
            let game_ok = version
                .get("game_versions")
                .and_then(|x| x.as_array())
                .map(|xs| xs.iter().any(|x| x.as_str() == Some(game_version.as_str())))
                .unwrap_or(false);
            let loader_ok = loader.is_empty()
                || version
                    .get("loaders")
                    .and_then(|x| x.as_array())
                    .map(|xs| {
                        xs.iter().any(|x| {
                            x.as_str()
                                .map(|s| s.eq_ignore_ascii_case(&loader))
                                .unwrap_or(false)
                        })
                    })
                    .unwrap_or(false);
            game_ok && loader_ok
        })
        .ok_or("没有找到匹配当前游戏版本和加载器的文件")?;
    let file = selected
        .get("files")
        .and_then(|x| x.as_array())
        .and_then(|xs| {
            xs.iter()
                .find(|x| x.get("primary").and_then(|v| v.as_bool()).unwrap_or(false))
                .or_else(|| xs.first())
        })
        .ok_or("该资源版本没有可下载文件")?;
    let url = file
        .get("url")
        .and_then(|x| x.as_str())
        .ok_or("下载地址为空")?;
    let filename = file
        .get("filename")
        .and_then(|x| x.as_str())
        .unwrap_or("resource.jar");
    let directory = app
        .path()
        .app_data_dir()
        .unwrap_or_else(|_| PathBuf::from("."))
        .join("downloads");
    fs::create_dir_all(&directory).map_err(|e| e.to_string())?;
    let target = directory.join(filename);
    let bytes = client
        .get(url)
        .send()
        .await
        .map_err(|e| format!("下载失败：{e}"))?
        .error_for_status()
        .map_err(|e| e.to_string())?
        .bytes()
        .await
        .map_err(|e| format!("读取下载内容失败：{e}"))?;
    fs::write(&target, &bytes).map_err(|e| format!("保存下载文件失败：{e}"))?;
    Ok(target.to_string_lossy().to_string())
}

#[tauri::command]
fn minimize(window: tauri::Window) -> Result<(), String> {
    window.minimize().map_err(|e| e.to_string())
}
#[tauri::command]
fn close(window: tauri::Window) -> Result<(), String> {
    window.close().map_err(|e| e.to_string())
}

fn main() {
    tauri::Builder::default()
        .manage(Runtime {
            system: Mutex::new(System::new_all()),
            disks: Mutex::new(Disks::new_with_refreshed_list()),
            last_network: Mutex::new((0, 0)),
            last_disk_sample: Mutex::new(Instant::now()),
            processes: Mutex::new(HashMap::new()),
            logs: Mutex::new(HashMap::new()),
            commands: Mutex::new(HashMap::new()),
        })
        .plugin(tauri_plugin_opener::init())
        .invoke_handler(tauri::generate_handler![
            app_info,
            updater::check_update,
            list_servers,
            save_servers,
            port_status,
            system_snapshot,
            java_discover,
            recommend_java,
            auto_config,
            scan_mods,
            server_query,
            download_modrinth,
            server_start,
            server_stop,
            server_command,
            server_logs,
            server_commands,
            minimize,
            close
        ])
        .run(tauri::generate_context!())
        .expect("error while running LetsPlayMC");
}
