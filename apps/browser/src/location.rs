//! Addresses: what the user types, what a world names, and what may be read.
use anyhow::{Context, Result, bail};
use std::path::Path;
use url::Url;

/// The address for typed text: a url, a file or a web site's name.
pub fn typed(text: &str) -> Result<Url> {
    let text = text.trim();
    let home = text.strip_prefix("~/").zip(std::env::home_dir());
    let home = home.map(|(rest, home)| home.join(rest).to_string_lossy().into_owned());
    let text = home.as_deref().unwrap_or(text);
    if text.is_empty() {
        bail!("no address");
    }
    if Path::new(text).exists() {
        return file(Path::new(text));
    }
    match Url::parse(text) {
        // `localhost:8000` parses as a url of the scheme `localhost`.
        Ok(url) if matches!(url.scheme(), "http" | "https" | "file") => Ok(url),
        // The page of a world that does not open says why.
        _ if Path::new(text).has_root() || text.starts_with(['.', '~']) => {
            let path = std::path::absolute(text)?;
            Url::from_file_path(path).map_err(|()| anyhow::anyhow!("{text}: not a file"))
        }
        // What follows the site can have an address of its own.
        _ if text
            .split(['/', '?', '#'])
            .next()
            .is_some_and(|start| start.ends_with(':')) =>
        {
            bail!("{text}: only http, https and file addresses open")
        }
        _ => {
            let local = text.starts_with("localhost") || text.starts_with("127.");
            let scheme = if local { "http" } else { "https" };
            Url::parse(&format!("{scheme}://{text}"))
                .map_err(|_| anyhow::anyhow!("{text}: neither a file nor a web address"))
        }
    }
}

pub fn file(path: &Path) -> Result<Url> {
    let path = dunce::canonicalize(path).context(path.display().to_string())?;
    Url::from_file_path(&path).map_err(|()| anyhow::anyhow!("{}: not a file", path.display()))
}

/// What a url in a document leads to from the document's directory, which may
/// come without the last slash.
pub fn resolve(directory: &str, url: &str) -> Result<Url> {
    let Ok(mut base) = Url::parse(directory) else {
        return Ok(Url::parse(url)?);
    };
    if !base.path().ends_with('/')
        && let Ok(mut path) = base.path_segments_mut()
    {
        path.push("");
    }
    Ok(base.join(url)?)
}

/// The address as the user would type it.
pub fn shown(url: &Url) -> String {
    let path = url.to_file_path().ok();
    path.map_or_else(|| url.to_string(), |p| p.to_string_lossy().into_owned())
}

/// A name for the window: the file's, or the host's.
pub fn name(url: &Url) -> String {
    let file = (url.path_segments()).and_then(|mut s| s.next_back().map(str::to_owned));
    let file = file.filter(|name| !name.is_empty());
    file.or_else(|| url.host_str().map(str::to_owned))
        .unwrap_or_else(|| url.to_string())
}

/// Whether the address names a world this browser shows, by its extension.
pub fn is_world(url: &Url) -> bool {
    let path = url.path().to_ascii_lowercase();
    let path = path.strip_suffix(".gz").unwrap_or(&path);
    let extension = path.rsplit('/').next().and_then(|n| n.rsplit_once('.'));
    extension.is_some_and(|(_, e)| {
        matches!(
            e,
            "x3d"
                | "x3dv"
                | "x3dj"
                | "json"
                | "x3dz"
                | "x3dvz"
                | "wrl"
                | "wrz"
                | "gltf"
                | "glb"
                | "spz"
                | "ply"
        )
    })
}

/// Whether a world at `from` may send the browser to `to`. A web page has no
/// business with the user's files.
pub fn may_open(from: &Url, to: &Url) -> bool {
    match to.scheme() {
        "http" | "https" | "mailto" => true,
        // Windows signs in to the computer of a file address.
        "file" => from.scheme() == "file" && (to.host().is_none() || to.host() == from.host()),
        _ => false,
    }
}

/// The people an email address leads to.
pub fn recipient(email: &Url) -> String {
    let to = percent_encoding::percent_decode_str(email.path());
    // On one line, in the order it is written.
    let plain = |c: char| match c {
        '\u{202a}'..='\u{202e}' | '\u{2066}'..='\u{2069}' => ' ',
        c if c.is_control() => ' ',
        c => c,
    };
    to.decode_utf8_lossy().chars().map(plain).collect()
}

/// Where a link leads, beginning with its site: `https://a.b@c.d/` is at c.d.
pub fn destination(url: &Url) -> String {
    let mut url = url.clone();
    // Addresses without a site have no user either.
    let _ = url.set_username("").and_then(|()| url.set_password(None));
    url.into()
}

// Some email programs attach any file that an address names.
fn plain_email(url: &Url) -> Url {
    let mut email = url.clone();
    email.set_fragment(None);
    let kept = url.query().map(|query| {
        let kept = query.split('&').filter(|part| {
            let name = part.split('=').next().unwrap_or("").to_ascii_lowercase();
            matches!(&*name, "subject" | "body" | "cc")
        });
        kept.collect::<Vec<_>>().join("&")
    });
    email.set_query(kept.as_deref().filter(|kept| !kept.is_empty()));
    email
}

/// Starts an email in the user's program for them.
pub fn open_email(url: &Url) -> std::io::Result<()> {
    let program = if cfg!(target_os = "macos") {
        "open"
    } else if cfg!(windows) {
        "explorer"
    } else {
        "xdg-open"
    };
    let mut child = std::process::Command::new(program)
        .arg(plain_email(url).as_str())
        .spawn()?;
    std::thread::spawn(move || child.wait());
    Ok(())
}

/// Whether an Anchor's parameters name a frame other than the world's own.
pub fn new_tab(parameters: &[String]) -> bool {
    let targets = parameters.iter().filter_map(|p| p.split_once('='));
    let mut targets = targets.filter(|(name, _)| name.trim().eq_ignore_ascii_case("target"));
    targets.next().is_some_and(|(_, target)| {
        let target = target.trim().to_ascii_lowercase();
        !matches!(target.as_str(), "" | "_self" | "_parent" | "_top")
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn typed_addresses() {
        let open = |text| typed(text).map(|u| u.to_string()).unwrap_or_default();
        assert_eq!(open(" example.com/a.x3d "), "https://example.com/a.x3d");
        assert_eq!(open("localhost:8000/a.x3d"), "http://localhost:8000/a.x3d");
        assert_eq!(open("http://a.b/c d.x3d"), "http://a.b/c%20d.x3d");
        let viewer = "a.b/view?world=https://c.d/e.x3d";
        assert_eq!(open(viewer), format!("https://{viewer}"));
        assert!(open("Cargo.toml").starts_with("file:///"));
        let missing = open("/missing.x3d");
        assert!(missing.starts_with("file:///") && missing.ends_with("/missing.x3d"));
        if cfg!(windows) {
            assert_eq!(open(r"C:\a\missing.x3d"), "file:///C:/a/missing.x3d");
        }
        assert!(open("./missing.x3d").ends_with("/browser/missing.x3d"));
        for bad in ["", "ftp://a.b/c.x3d", "a file.x3d", "x3d:a"] {
            assert!(typed(bad).is_err(), "{bad}");
        }
    }

    #[test]
    fn urls_start_from_the_directory() {
        for base in ["https://a.b/w/parts", "https://a.b/w/parts/"] {
            let to = |url| resolve(base, url).unwrap().to_string();
            assert_eq!(to("x.png"), "https://a.b/w/parts/x.png");
            assert_eq!(to("../x.png"), "https://a.b/w/x.png");
            assert_eq!(to("data:,a"), "data:,a");
        }
        assert_eq!(
            resolve("", "https://a.b/").unwrap().as_str(),
            "https://a.b/"
        );
        assert!(resolve("", "x.png").is_err());
    }

    #[test]
    fn worlds_and_pages() {
        let url = |text: &str| Url::parse(text).unwrap();
        for world in ["a.x3d#Top", "b/a.WRL", "a.x3dv.gz?v=2", "a.glb"] {
            assert!(is_world(&url(&format!("https://a.b/{world}"))), "{world}");
        }
        for page in ["", "a.html", "a.x3d/", "x3d"] {
            assert!(!is_world(&url(&format!("https://a.b/{page}"))), "{page}");
        }
        let (web, file) = (url("https://a.b/c.x3d"), url("file:///a/b.x3d"));
        assert!(may_open(&web, &web) && may_open(&file, &web) && may_open(&file, &file));
        assert!(!may_open(&file, &url("file://a.b/c/d.x3d")));
        assert!(!may_open(&web, &file) && !may_open(&file, &url("javascript:x")));
    }

    #[test]
    fn an_email_attaches_nothing() {
        let text = "mailto:a%40b.c?subject=Hi%20you&Attach=/etc/passwd&body=x&attachment=y#z";
        let url = Url::parse(text).unwrap();
        let plain = "mailto:a%40b.c?subject=Hi%20you&body=x";
        assert_eq!(plain_email(&url).as_str(), plain);
        assert_eq!(recipient(&url), "a@b.c");
        let url = Url::parse("mailto:a@b.c%0A%E2%80%AEd").unwrap();
        assert_eq!(recipient(&url), "a@b.c  d");
    }

    #[test]
    fn a_destination_begins_with_its_site() {
        let to = |text| destination(&Url::parse(text).unwrap());
        assert_eq!(to("https://bank.example:x@c.d/e?f"), "https://c.d/e?f");
        assert_eq!(to("https://c.d/@e"), "https://c.d/@e");
    }

    #[test]
    fn targets() {
        let opens = |p: &str| new_tab(&["width=3".into(), p.into()]);
        assert!(opens("target=_blank") && opens(" TARGET = map "));
        assert!(!opens("target=_self") && !opens("target=_TOP") && !opens("target="));
        assert!(!opens("_blank") && !new_tab(&[]));
    }
}
