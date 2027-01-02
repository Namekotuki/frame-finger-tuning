//! Check public release metadata only, never fetch or launch an executable.
//!
//! The update source is this fork (Namekotuki/frame-finger-tuning), not
//! upstream: an upstream build would remove the fork's changes. The fork
//! has published no GitHub Release yet, so `releases/latest` answers 404;
//! that is treated as "no update", not as a check failure. Note that the
//! `latest` endpoint never returns drafts or prereleases, so a future
//! fork build that should reach the in-app check must be published as a
//! normal (non-prerelease) release -- even though its tag carries a
//! `-forkN` suffix -- or this check must switch to listing releases.
use std::{
    env, os::windows::process::CommandExt, path::PathBuf, process::Command, sync::mpsc, thread,
};
const API: &str = "https://api.github.com/repos/Namekotuki/frame-finger-tuning/releases/latest";
pub const PAGE: &str = "https://github.com/Namekotuki/frame-finger-tuning/releases/latest";

// Ordering key for one version: the numeric base first, then the suffix
// class. A `-forkN` build is derived from the plain base release, so it
// counts as newer than the plain base (1.1.3 < 1.1.3-fork1 < 1.1.3-fork2
// < 1.1.4-fork1), while `-alpha`/`-pre-N` builds count as older than the
// plain base. In particular a plain same-base tag is never offered as an
// update over an installed `-forkN` build.
fn version(v: &str) -> Option<([u32; 3], u8, u32)> {
    let v = v.strip_prefix('v').unwrap_or(v);
    let (base, class, number) = match v.split_once('-') {
        None => (v, 1, 0),
        Some((base, suffix)) => {
            let (class, digits) = if let Some(n) = suffix.strip_prefix("fork") {
                (2, n)
            } else if let Some(n) = suffix.strip_prefix("alpha") {
                (0, n)
            } else if let Some(n) = suffix.strip_prefix("pre-") {
                (0, n)
            } else {
                return None;
            };
            if digits.len() > 3 || !digits.bytes().all(|c| c.is_ascii_digit()) {
                return None;
            }
            // "-alpha" without a number is the zeroth alpha; "-fork"
            // and "-pre-" always carry their number.
            if digits.is_empty() && suffix != "alpha" {
                return None;
            }
            (base, class, digits.parse().unwrap_or(0))
        }
    };
    let mut parts = base.split('.');
    let mut result = [0; 3];
    for part in &mut result {
        let s = parts.next()?;
        if s.is_empty() || s.len() > 6 || !s.bytes().all(|c| c.is_ascii_digit()) {
            return None;
        }
        *part = s.parse().ok()?;
    }
    parts.next().is_none().then_some((result, class, number))
}
fn release(data: &[u8], local: &str) -> Result<Option<String>, ()> {
    let v: serde_json::Value = serde_json::from_slice(data).map_err(|_| ())?;
    if v["draft"] != false || v["prerelease"] != false {
        return Err(());
    }
    let tag = v["tag_name"].as_str().ok_or(())?;
    let published = version(tag).ok_or(())?;
    let installed = version(local).ok_or(())?;
    Ok((published > installed).then(|| tag.trim_start_matches('v').to_string()))
}
// `curl --write-out` appends "\n<http_code>" to the body. A 404 from
// `releases/latest` means the fork has no (non-prerelease) release yet:
// report "no update" instead of a failed check.
fn parse_response(data: &[u8], local: &str) -> Result<Option<String>, ()> {
    let text = std::str::from_utf8(data).map_err(|_| ())?;
    let (body, code) = text.rsplit_once('\n').ok_or(())?;
    match code.trim() {
        "200" => release(body.as_bytes(), local),
        "404" => Ok(None),
        _ => Err(()),
    }
}
fn query() -> Result<Option<String>, ()> {
    let system = PathBuf::from(env::var_os("SystemRoot").ok_or(())?);
    if !system.is_absolute() {
        return Err(());
    }
    let response = Command::new(system.join("System32/curl.exe"))
        .creation_flags(0x08000000)
        .args([
            "--disable",
            "--silent",
            "--connect-timeout",
            "4",
            "--max-time",
            "9",
            "--max-filesize",
            "524288",
            "--user-agent",
            "FrameFingerTuning",
            "--header",
            "Accept: application/vnd.github+json",
            "--write-out",
            "\n%{http_code}",
            API,
        ])
        .output()
        .map_err(|_| ())?;
    if !response.status.success() {
        return Err(());
    }
    parse_response(&response.stdout, env!("CARGO_PKG_VERSION"))
}
pub fn check() -> mpsc::Receiver<Result<Option<String>, ()>> {
    let (tx, rx) = mpsc::channel();
    thread::spawn(move || {
        let _ = tx.send(query());
    });
    rx
}
#[cfg(test)]
mod tests {
    use super::*;
    fn tag(t: &str) -> Vec<u8> {
        serde_json::json!({"tag_name":t,"draft":false,"prerelease":false})
            .to_string()
            .into_bytes()
    }
    #[test]
    fn versions() {
        for (tag_name, expected) in [
            ("v1.0.0", None),
            ("1.0.1", None),
            ("v1.0.10", Some("1.0.10")),
            ("v2.0.0", Some("2.0.0")),
        ] {
            let mut obj =
                serde_json::json!({"tag_name":tag_name,"draft":false,"prerelease":false});
            assert_eq!(
                release(obj.to_string().as_bytes(), "1.0.1")
                    .unwrap()
                    .as_deref(),
                expected
            );
            obj["prerelease"] = true.into();
            assert!(release(obj.to_string().as_bytes(), "1.0.1").is_err());
        }
        for s in [
            "v1.0.2-beta",
            "v1.2",
            "v1.2.3.4",
            "v9.9.9/other",
            "v9.1.+1",
            "v1.1.3-fork",
            "v1.1.3-fork1000",
            "v1.1.3-forkx",
        ] {
            assert!(version(s).is_none(), "{s}");
        }
        assert!(release(b"{}", "1.0.0").is_err());
        let same = br#"{"tag_name":"v1.1.1","draft":false,"prerelease":false}"#;
        assert_eq!(
            release(same, "1.1.1-pre-2").unwrap().as_deref(),
            Some("1.1.1")
        );
        assert_eq!(release(same, "1.1.2-pre-2").unwrap(), None);
        assert_eq!(
            release(same, "1.1.1-alpha").unwrap().as_deref(),
            Some("1.1.1")
        );
        assert_eq!(release(same, "1.1.3-alpha").unwrap(), None);
        assert_eq!(
            release(same, "1.1.1-alpha2").unwrap().as_deref(),
            Some("1.1.1")
        );
    }
    #[test]
    fn fork_versions() {
        // Same base: the plain tag is not an update over a fork build,
        // and the same fork build is not an update over itself.
        assert_eq!(release(&tag("v1.1.3"), "1.1.3-fork1").unwrap(), None);
        assert_eq!(
            release(&tag("v1.1.3-fork1"), "1.1.3-fork1").unwrap(),
            None
        );
        // A higher fork number, or a fork build of a newer base, is.
        assert_eq!(
            release(&tag("v1.1.3-fork2"), "1.1.3-fork1")
                .unwrap()
                .as_deref(),
            Some("1.1.3-fork2")
        );
        assert_eq!(
            release(&tag("v1.1.4-fork1"), "1.1.3-fork9")
                .unwrap()
                .as_deref(),
            Some("1.1.4-fork1")
        );
        assert_eq!(
            release(&tag("v1.1.4-fork1"), "1.1.3-fork1")
                .unwrap()
                .as_deref(),
            Some("1.1.4-fork1")
        );
        // Fork build over the plain base or an alpha of the same base.
        assert_eq!(
            release(&tag("v1.1.3-fork1"), "1.1.3").unwrap().as_deref(),
            Some("1.1.3-fork1")
        );
        assert_eq!(
            release(&tag("v1.1.3-fork1"), "1.1.3-alpha")
                .unwrap()
                .as_deref(),
            Some("1.1.3-fork1")
        );
        // Older fork builds are not updates.
        assert_eq!(
            release(&tag("v1.1.3-fork1"), "1.1.3-fork2").unwrap(),
            None
        );
        assert_eq!(
            release(&tag("v1.1.2-fork5"), "1.1.3-fork1").unwrap(),
            None
        );
    }
    #[test]
    fn no_release_yet_is_no_update() {
        // 404 from releases/latest (fork has published nothing yet).
        assert_eq!(
            parse_response(b"{\"message\":\"Not Found\"}\n404", "1.1.3-fork1").unwrap(),
            None
        );
        let mut body = tag("v1.1.3-fork2");
        body.extend_from_slice(b"\n200");
        assert_eq!(
            parse_response(&body, "1.1.3-fork1").unwrap().as_deref(),
            Some("1.1.3-fork2")
        );
        assert!(parse_response(b"rate limited\n403", "1.1.3-fork1").is_err());
        assert!(parse_response(b"no status line", "1.1.3-fork1").is_err());
    }
    #[test]
    #[ignore = "Requires access to the public GitHub Releases API"]
    fn live_release() {
        assert!(query().is_ok());
    }
}
