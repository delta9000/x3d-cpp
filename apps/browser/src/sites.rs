//! The web sites that worlds load files from, apart from their own.
use serde::{Deserialize, Serialize};
use std::sync::{Arc, Mutex, PoisonError};
use url::Url;

#[derive(Clone, Copy, Debug, Default, Deserialize, PartialEq, Serialize)]
#[serde(rename_all = "snake_case")]
pub enum Reach {
    /// The user is asked about a site that is not listed.
    #[default]
    Ask,
    Listed,
    All,
}

/// Which other sites every world may load from.
#[derive(Clone, Debug, Default, Deserialize, PartialEq, Serialize)]
#[serde(default)]
pub struct Policy {
    pub reach: Reach,
    /// Sites with spaces, commas or lines between them. `*.a.b` stands for all
    /// below `a.b`.
    pub listed: String,
}
impl Policy {
    /// Whether worlds may load from a site, or None where the user is asked.
    pub fn allows(&self, site: &str) -> Option<bool> {
        let split = |c: char| c.is_whitespace() || c == ',';
        let mut listed = self.listed.split(split).filter(|entry| !entry.is_empty());
        if self.reach == Reach::All || listed.any(|entry| matches(entry, site)) {
            return Some(true);
        }
        (self.reach == Reach::Listed).then_some(false)
    }
}

/// The policy, which the window sets and every world follows from then on.
#[derive(Clone, Default)]
pub struct Sites(Arc<Mutex<Policy>>);
impl Sites {
    pub fn set(&self, policy: &Policy) {
        let mut kept = self.0.lock().unwrap_or_else(PoisonError::into_inner);
        if *kept != *policy {
            kept.clone_from(policy);
        }
    }
    pub fn allows(&self, site: &str) -> Option<bool> {
        let policy = self.0.lock().unwrap_or_else(PoisonError::into_inner);
        policy.allows(site)
    }
}

/// The server a web address names, with its port where that is not the usual one.
pub fn site(url: &Url) -> String {
    let host = url.host_str().unwrap_or("").trim_end_matches('.');
    match url.port() {
        Some(port) => format!("{host}:{port}"),
        None => host.to_owned(),
    }
}

fn matches(entry: &str, site: &str) -> bool {
    let (below, name) = match entry.strip_prefix("*.") {
        Some(name) => (true, name),
        None => (false, entry),
    };
    // As the user has copied it, or in the letters of its own language.
    let named = match name.contains("://") {
        true => Url::parse(name),
        false => Url::parse(&format!("https://{name}")),
    };
    let Ok(named) = named.map(|url| self::site(&url)) else {
        return false;
    };
    if below {
        let above = site.strip_suffix(&named);
        return !named.is_empty()
            && above.is_some_and(|rest| rest.len() > 1 && rest.ends_with('.'));
    }
    named == site
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_site_is_a_server() {
        let of = |url: &str| site(&Url::parse(url).unwrap());
        assert_eq!(of("https://u:p@A.b/c.png"), "a.b");
        assert_eq!(of("http://a.b./c.png"), "a.b");
        assert_eq!(of("http://a.b:8000/"), "a.b:8000");
        assert_eq!(of("http://[::1]/"), "[::1]");
    }

    #[test]
    fn listed_sites_are_not_asked_about() {
        let mut policy = Policy {
            reach: Reach::Ask,
            listed: "a.b, *.C.d\nhttps://e.f/g h.i:8000 *. bücher.de".into(),
        };
        for site in [
            "a.b",
            "x.c.d",
            "x.y.c.d",
            "e.f",
            "h.i:8000",
            "xn--bcher-kva.de",
        ] {
            assert_eq!(policy.allows(site), Some(true), "{site}");
        }
        let others = ["x.a.b", "c.d", "xc.d", "a.b:81", "h.i", "a.b.evil.com"];
        for site in others {
            assert_eq!(policy.allows(site), None, "{site}");
        }
        policy.reach = Reach::Listed;
        assert_eq!(
            (policy.allows("a.b"), policy.allows("c.d")),
            (Some(true), Some(false))
        );
        policy.reach = Reach::All;
        assert_eq!(policy.allows("c.d"), Some(true));
    }
}
