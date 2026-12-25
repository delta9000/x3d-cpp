//! The text of a world's file, for reading.
use std::{io::Read, ops::Range, sync::Arc};

/// The longest text that is shown.
const LIMIT: usize = 4 << 20;

/// None for a file that is not text.
pub fn text(bytes: &[u8]) -> Option<Arc<str>> {
    let mut unpacked = Vec::new();
    let mut bytes = bytes;
    if bytes.starts_with(&[0x1f, 0x8b]) {
        let packed = flate2::read::MultiGzDecoder::new(bytes);
        packed
            .take(LIMIT as u64 + 1)
            .read_to_end(&mut unpacked)
            .ok()?;
        bytes = &unpacked;
    }
    let shown = &bytes[..bytes.len().min(LIMIT)];
    if shown.contains(&0) {
        return None;
    }
    let mut text = String::from_utf8_lossy(shown).into_owned();
    if shown.len() < bytes.len() {
        text.push_str("\n… the rest is not shown");
    }
    Some(text.into())
}

/// Finds the line that names a file, for a message that begins with its
/// address, and adds it to the message.
pub fn locate(source: &str, message: &mut String) -> Option<usize> {
    let (address, _) = message.split_once(": ")?;
    let name = address.split(['?', '#']).next().unwrap_or(address);
    let name = name.rsplit('/').next().unwrap_or(name).replace("%20", " ");
    if name.is_empty() {
        return None;
    }
    let edge = |c: Option<char>| c.is_none_or(|c| !(c.is_alphanumeric() || "-_.".contains(c)));
    let at = source.match_indices(&name).map(|(at, _)| at).find(|&at| {
        edge(source[..at].chars().next_back()) && edge(source[at + name.len()..].chars().next())
    })?;
    let line = source[..at].matches('\n').count() + 1;
    message.push_str(&format!(" (line {line})"));
    Some(line)
}

/// A text and where its lines are.
pub struct Source {
    pub text: Arc<str>,
    pub lines: Vec<Range<usize>>,
}
impl Source {
    pub fn new(text: Arc<str>) -> Self {
        let mut start = 0;
        let lines = text.split_inclusive('\n').map(|line| {
            let end = start + line.trim_end().len();
            let range = start..end;
            start += line.len();
            range
        });
        Self {
            lines: lines.collect(),
            text,
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::io::Write;

    #[test]
    fn a_missing_file_is_found_in_the_source() {
        let source = "<Scene>\n<Inline url='\"notgone.x3d\"'/>\n<Inline url='\"a/gone.x3d#V\"'/>\n";
        let located = |message: &str| {
            let mut message = message.to_owned();
            let line = locate(source, &mut message);
            (message, line)
        };
        let missing = "file:///w/a/gone.x3d: there is no such file";
        assert_eq!(located(missing), (format!("{missing} (line 3)"), Some(3)));
        for unknown in [
            "https://a.b/: refused",
            "file:///w/other.png: x",
            "no sound",
        ] {
            assert_eq!(located(unknown), (unknown.to_owned(), None));
        }
    }

    #[test]
    fn packed_text_and_no_text() {
        let mut packer = flate2::write::GzEncoder::new(Vec::new(), Default::default());
        packer.write_all(b"#X3D\r\n\nGroup {}").unwrap();
        let source = Source::new(text(&packer.finish().unwrap()).unwrap());
        let lines: Vec<_> = source
            .lines
            .iter()
            .map(|l| &source.text[l.clone()])
            .collect();
        assert_eq!(lines, ["#X3D", "", "Group {}"]);
        assert!(text(b"glTF\x02\0\0\0").is_none() && text(b"\x1f\x8bno").is_none());

        // A small file can unpack to a huge one.
        let mut packer = flate2::write::GzEncoder::new(Vec::new(), Default::default());
        packer.write_all(&vec![b' '; 3 * LIMIT]).unwrap();
        let long = text(&packer.finish().unwrap()).unwrap();
        assert!(long.len() < LIMIT + 100 && long.ends_with("not shown"));
    }
}
