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
