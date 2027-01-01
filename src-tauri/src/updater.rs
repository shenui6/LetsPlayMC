use semver::Version;
use serde::{Deserialize, Serialize};
use tauri::AppHandle;

const RELEASES: &str = "https://api.github.com/repos/shenui6/LetsPlayMC/releases?per_page=30";
const DOWNLOAD: &str = "https://github.com/shenui6/LetsPlayMC/releases/download";

#[derive(Deserialize)]
struct Release {
    tag_name: String,
    draft: bool,
    prerelease: bool,
    body: Option<String>,
    assets: Vec<Asset>,
}

#[derive(Deserialize)]
struct Asset {
    name: String,
    browser_download_url: String,
}

#[derive(Serialize)]
pub struct Update {
    version: String,
    notes: String,
    url: String,
}

fn platform_suffix(os: &str, architecture: &str) -> Option<String> {
    let arch = match architecture {
        "x86_64" => "amd64",
        "aarch64" => "arm64",
        _ => return None,
    };
    let (platform, extension) = match os {
        "windows" => ("Windows", "zip"),
        "macos" => ("macOS", "zip"),
        "linux" => ("Linux", "tar.gz"),
        _ => return None,
    };
    Some(format!("{platform}-{arch}-tauri-portable.{extension}"))
}

fn select_update(
    releases: Vec<Release>,
    current: &Version,
    suffix: &str,
    include_dev: bool,
) -> Option<Update> {
    releases
        .into_iter()
        .filter_map(|release| {
            let version = Version::parse(release.tag_name.strip_prefix('v')?).ok()?;
            if release.draft
                || (!include_dev && (release.prerelease || !version.pre.is_empty()))
                || version.cmp_precedence(current).is_le()
            {
                return None;
            }
            let name = format!("LetsPlayMC-{version}-{suffix}");
            let url = format!("{DOWNLOAD}/{}/{name}", release.tag_name);
            release
                .assets
                .iter()
                .find(|asset| asset.name == name && asset.browser_download_url == url)?;
            Some((
                version,
                Update {
                    version: release.tag_name,
                    notes: release.body.unwrap_or_default(),
                    url,
                },
            ))
        })
        .max_by(|a, b| a.0.cmp_precedence(&b.0))
        .map(|(_, update)| update)
}

#[tauri::command]
pub async fn check_update(app: AppHandle, include_dev: bool) -> Result<Option<Update>, String> {
    let Some(suffix) = platform_suffix(std::env::consts::OS, std::env::consts::ARCH) else {
        return Ok(None);
    };
    let client = reqwest::Client::builder()
        .timeout(std::time::Duration::from_secs(12))
        .user_agent("LetsPlayMC updater")
        .build()
        .map_err(|e| e.to_string())?;
    let response = client
        .get(RELEASES)
        .send()
        .await
        .map_err(|e| e.to_string())?;
    let releases: Vec<Release> = response
        .error_for_status()
        .map_err(|e| e.to_string())?
        .json()
        .await
        .map_err(|e| e.to_string())?;
    Ok(select_update(
        releases,
        &app.package_info().version,
        &suffix,
        include_dev,
    ))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn only_selects_the_correct_platform_and_tauri_format() {
        let suffix = platform_suffix("linux", "aarch64").unwrap();
        assert_eq!(suffix, "Linux-arm64-tauri-portable.tar.gz");
        assert_eq!(
            platform_suffix("windows", "x86_64").unwrap(),
            "Windows-amd64-tauri-portable.zip"
        );
        assert_eq!(
            platform_suffix("macos", "aarch64").unwrap(),
            "macOS-arm64-tauri-portable.zip"
        );
        let release = |v: &str, suffix: &str, prerelease| {
            let name = format!("LetsPlayMC-{v}-{suffix}");
            Release {
                tag_name: format!("v{v}"),
                draft: false,
                prerelease,
                body: None,
                assets: vec![Asset {
                    browser_download_url: format!("{DOWNLOAD}/v{v}/{name}"),
                    name,
                }],
            }
        };
        let list = || {
            vec![
                release("9.0.0", "Linux-arm64-portable.tar.gz", false),
                release("8.0.0", "Linux-amd64-tauri-portable.tar.gz", false),
                release("7.0.0", "Linux-arm64-tauri-portable.zip", false),
                release("2.0.0-dev.1", &suffix, true),
                release("1.1.0", &suffix, false),
            ]
        };
        let current = Version::parse("1.0.0").unwrap();
        assert_eq!(
            select_update(list(), &current, &suffix, false)
                .unwrap()
                .version,
            "v1.1.0"
        );
        assert_eq!(
            select_update(list(), &current, &suffix, true)
                .unwrap()
                .version,
            "v2.0.0-dev.1"
        );
        assert!(select_update(list(), &Version::parse("1.1.0").unwrap(), &suffix, false).is_none());
    }
}
