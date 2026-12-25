//! Which font has a character, and the shaping of a line with it.
use super::atlas::{Atlas, EM, Outline, Placed};
use fontique::{
    Attributes, Blob, Collection, FallbackKey, FamilyId, FontInfoOverride, FontStyle, FontWeight,
    FontWidth, GenericFamily, Language, QueryFamily, QueryFont, QueryStatus, SourceCache,
};
use harfrust::{Buffer, Direction, ShapeOptions, ShaperFont};
use skrifa::{GlyphId, MetadataProvider, outline::DrawSettings, prelude::Size};
use std::{
    collections::{HashMap, HashSet},
    ops::Range,
    sync::{Arc, LazyLock, Mutex},
};
use unicode_bidi::{Level, ParagraphBidiInfo};
use unicode_script::{Script, UnicodeScript};
use unicode_segmentation::UnicodeSegmentation;

/// Bytes of a line that are laid out.
const LONGEST: usize = 1 << 16;
/// Characters and glyphs remembered. A world can ask for any.
const KNOWN: usize = 1 << 17;
/// How much a font without a bold face is thickened, in ems on every side.
const BOLDER: f32 = 0.015;

/// What a FontStyle asks for.
#[derive(Clone, PartialEq, Eq, Hash)]
pub struct Style {
    pub family: String,
    pub bold: bool,
    pub italic: bool,
    pub language: String,
    /// The file that holds the Text: 0 is the world, others are its Inlines.
    pub scope: u64,
}
impl Style {
    pub fn new(family: &str, style: &str, language: &str, scope: u64) -> Self {
        Self {
            family: family.into(),
            bold: style.contains("BOLD"),
            italic: style.contains("ITALIC"),
            language: language.into(),
            scope,
        }
    }
    // §15.4.1 of ISO/IEC 19775-1 names three families every browser has.
    fn generic(&self) -> Option<GenericFamily> {
        match self.family.as_str() {
            "SERIF" => Some(GenericFamily::Serif),
            "SANS" => Some(GenericFamily::SansSerif),
            "TYPEWRITER" => Some(GenericFamily::Monospace),
            _ => None,
        }
    }
}

struct Face {
    font: harfrust::Font,
    blob: Blob<u8>,
    index: u32,
    bolder: f32,
    // Sideways for each em upwards.
    slant: f32,
    em: f32,
    ascent: f32,
    descent: f32,
}
impl Face {
    fn new(found: &QueryFont) -> Option<Self> {
        let (data, _) = found.blob.clone().into_raw_parts();
        let font = harfrust::Font::new(data, found.index)?;
        let synthesis = found.synthesis;
        let variations = synthesis.variation_settings();
        let variations = variations.iter().map(|(tag, value)| {
            let tag = harfrust::Tag::new(&tag.into_bytes());
            (tag, *value)
        });
        let font = font.instance_builder().variations(variations).build();
        let em = f32::from(font.units_per_em().max(1));
        let tables = skrifa::FontRef::from_index(found.blob.as_ref(), found.index).ok()?;
        let metrics = tables.metrics(Size::new(1.), font.normalized_coords());
        Some(Self {
            font,
            blob: found.blob.clone(),
            index: found.index,
            bolder: if synthesis.embolden() { BOLDER } else { 0. },
            slant: synthesis.skew().unwrap_or(0.).to_radians().tan(),
            em,
            ascent: metrics.ascent.max(0.),
            descent: metrics.descent.min(0.),
        })
    }
    fn outline(&self, glyph: u32) -> Option<Outline> {
        let font = skrifa::FontRef::from_index(self.blob.as_ref(), self.index).ok()?;
        let glyph = font.outline_glyphs().get(GlyphId::new(glyph))?;
        let mut pen = Pen {
            slant: self.slant,
            ..Default::default()
        };
        let settings = DrawSettings::unhinted(Size::new(1.), self.font.normalized_coords());
        glyph.draw(settings, &mut pen).ok()?;
        Some(pen.outline)
    }
}

#[derive(Default)]
struct Pen {
    outline: Outline,
    at: [f32; 2],
    slant: f32,
}
impl Pen {
    // Steps of a curve this long, for a quarter of a texel at most.
    fn curve(&mut self, length: f32, point: impl Fn(f32) -> [f32; 2]) {
        let steps = ((length * EM / 2.).sqrt() * 2.).ceil().clamp(1., 64.) as usize;
        for i in 1..=steps {
            let [x, y] = point(i as f32 / steps as f32);
            self.push(x, y);
        }
    }
    fn push(&mut self, x: f32, y: f32) {
        self.at = [x, y];
        if let Some(contour) = self.outline.contours.last_mut() {
            contour.push([x + self.slant * y, y]);
        }
    }
}
fn distance(points: &[[f32; 2]]) -> f32 {
    let step = |p: &[[f32; 2]]| (p[1][0] - p[0][0]).hypot(p[1][1] - p[0][1]);
    points.windows(2).map(step).sum()
}
impl skrifa::outline::OutlinePen for Pen {
    fn move_to(&mut self, x: f32, y: f32) {
        self.outline.contours.push(Vec::new());
        self.push(x, y);
    }
    fn line_to(&mut self, x: f32, y: f32) {
        self.push(x, y);
    }
    fn quad_to(&mut self, cx: f32, cy: f32, x: f32, y: f32) {
        let p = [self.at, [cx, cy], [x, y]];
        self.curve(distance(&p), |t| {
            let s = 1. - t;
            [0, 1].map(|i| s * s * p[0][i] + 2. * s * t * p[1][i] + t * t * p[2][i])
        });
    }
    fn curve_to(&mut self, ax: f32, ay: f32, bx: f32, by: f32, x: f32, y: f32) {
        let p = [self.at, [ax, ay], [bx, by], [x, y]];
        self.curve(distance(&p), |t| {
            let s = 1. - t;
            let w = [s * s * s, 3. * s * s * t, 3. * s * t * t, t * t * t];
            [0, 1].map(|i| (0..4).map(|k| w[k] * p[k][i]).sum())
        });
    }
    fn close(&mut self) {}
}

/// One character by itself.
#[derive(Debug)]
pub struct Glyph {
    pub advance: f32,
    pub ascent: f32,
    pub descent: f32,
    pub placed: Option<Placed>,
}

/// A line's glyphs, in ems from where it starts.
#[derive(Default, Debug)]
pub struct Line {
    pub advance: f32,
    pub ascent: f32,
    pub descent: f32,
    pub glyphs: Vec<Placed>,
}

// A part of a line in one font, script and direction.
struct Run {
    text: Range<usize>,
    face: usize,
    script: Script,
}

/// A font file of a world, and what the world calls its font.
#[derive(Clone)]
pub struct Own {
    pub family: String,
    pub file: Blob<u8>,
    /// The files of the world whose Text can use it.
    pub scopes: Vec<u64>,
}

// The fonts that the Text of one file can use.
struct View {
    // The common fonts and those the world brings for this file.
    collection: Collection,
    own: HashSet<String>,
    // Families that a font on its way may have.
    loading: HashSet<String>,
}
impl View {
    fn new(common: &Common) -> Self {
        Self {
            collection: common.collection.clone(),
            own: HashSet::new(),
            loading: HashSet::new(),
        }
    }
    fn add(&mut self, own: &Own) {
        let found = self.collection.register_fonts(own.file.clone(), None);
        // Another name for the only family in the file.
        if found.len() == 1 && !own.family.is_empty() {
            let named = FontInfoOverride {
                family_name: Some(&own.family),
                ..Default::default()
            };
            (self.collection).register_fonts(own.file.clone(), Some(named));
            self.own.insert(own.family.clone());
        }
        for (family, _) in found {
            let name = self.collection.family_name(family);
            self.own.extend(name.map(str::to_owned));
        }
    }
}

// The fonts every world has. Those of the system are looked up once.
#[derive(Clone)]
struct Common {
    collection: Collection,
    // The fonts in the program, for a machine without any.
    bundled: Vec<FamilyId>,
}
static SYSTEM: LazyLock<Mutex<Common>> = LazyLock::new(|| Mutex::new(Common::new(true)));

pub fn find() {
    LazyLock::force(&SYSTEM);
}

/// The fonts of one world, and the glyphs it has asked for.
pub struct Fonts {
    common: Common,
    // By the number of the file; the others have only the common fonts.
    views: HashMap<u64, View>,
    others: View,
    sources: SourceCache,
    faces: Vec<Face>,
    numbers: HashMap<(u64, u32, FamilyId, [bool; 2]), usize>,
    chosen: HashMap<(Style, char), Option<usize>>,
    placed: HashMap<(usize, u32), Option<Placed>>,
    pub atlas: Atlas,
    buffer: Buffer,
}

impl Common {
    fn new(system_fonts: bool) -> Self {
        let mut collection = Collection::new(fontique::CollectionOptions {
            system_fonts,
            ..Default::default()
        });
        let mut bundled = Vec::new();
        for data in [
            epaint_default_fonts::UBUNTU_LIGHT,
            epaint_default_fonts::HACK_REGULAR,
            epaint_default_fonts::NOTO_EMOJI_REGULAR,
        ] {
            let families = collection.register_fonts(Blob::new(Arc::new(data)), None);
            bundled.extend(families.into_iter().map(|(family, _)| family));
        }
        Self {
            collection,
            bundled,
        }
    }
}

impl Fonts {
    pub fn new(system_fonts: bool) -> Self {
        let common = if system_fonts {
            super::lock(&SYSTEM).clone()
        } else {
            Common::new(false)
        };
        Self {
            others: View::new(&common),
            views: HashMap::new(),
            common,
            sources: SourceCache::default(),
            faces: Vec::new(),
            numbers: HashMap::new(),
            chosen: HashMap::new(),
            placed: HashMap::new(),
            atlas: Atlas::default(),
            buffer: Buffer::new(),
        }
    }

    /// Replaces the world's own fonts. Every glyph has to be asked for again.
    pub fn bring(&mut self, files: &[Own]) {
        self.views.clear();
        for own in files {
            for &scope in &own.scopes {
                self.view(scope).add(own);
            }
        }
        self.sources = SourceCache::default();
        self.faces.clear();
        self.numbers.clear();
        self.chosen.clear();
        self.placed.clear();
        self.atlas.clear();
    }

    /// A font with this family is on its way to these files.
    pub fn expect(&mut self, family: &str, scopes: &[u64]) {
        for &scope in scopes {
            self.view(scope).loading.insert(family.into());
        }
    }
    fn view(&mut self, scope: u64) -> &mut View {
        let new = || View::new(&self.common);
        self.views.entry(scope).or_insert_with(new)
    }

    /// Whether there is such a family.
    pub fn has(&mut self, style: &Style) -> bool {
        let view = self.views.get_mut(&style.scope);
        let view = view.unwrap_or(&mut self.others);
        style.generic().is_some() || view.collection.family_id(&style.family).is_some()
    }
    /// Whether such a family may come.
    pub fn expects(&self, style: &Style) -> bool {
        let view = self.views.get(&style.scope);
        view.is_some_and(|view| view.loading.contains(&style.family))
    }

    // The font that draws a character, the nearest to the style first.
    fn face(&mut self, style: &Style, c: char) -> Option<usize> {
        let key = (style.clone(), c);
        if let Some(face) = self.chosen.get(&key) {
            return *face;
        }
        let view = self.views.get_mut(&style.scope);
        let view = view.unwrap_or(&mut self.others);
        // A world may bring its own SERIF.
        let first = match style.generic() {
            Some(generic) if !view.own.contains(&style.family) => QueryFamily::Generic(generic),
            _ => QueryFamily::Named(&style.family),
        };
        let mono = style.generic() == Some(GenericFamily::Monospace);
        let mut bundled = self.common.bundled.clone();
        if mono {
            bundled.swap(0, 1);
        }
        let attributes = Attributes::new(
            FontWidth::NORMAL,
            if style.italic {
                FontStyle::Italic
            } else {
                FontStyle::Normal
            },
            if style.bold {
                FontWeight::BOLD
            } else {
                FontWeight::NORMAL
            },
        );
        let script = fontique::Script::from_bytes(tag(c.script()));
        let language = Language::parse(&style.language).ok();
        let mut found = None;
        // The style's fonts and those for the script, then any that may have it.
        let common = [GenericFamily::SansSerif, GenericFamily::Serif].map(QueryFamily::Generic);
        let last = common
            .into_iter()
            .chain(bundled.iter().map(|&id| QueryFamily::Id(id)));
        for (families, fallbacks) in [(vec![first], true), (last.collect(), false)] {
            let mut query = view.collection.query(&mut self.sources);
            query.set_families(families);
            query.set_attributes(attributes);
            if fallbacks {
                query.set_fallbacks(FallbackKey::new(script, language.as_ref()));
            }
            query.matches_with(|font| {
                if has_glyph(font, c) {
                    found = Some(font.clone());
                    return QueryStatus::Stop;
                }
                QueryStatus::Continue
            });
            if found.is_some() {
                break;
            }
        }
        let face = found.and_then(|font| self.number(&font, style));
        if self.chosen.len() >= KNOWN {
            self.chosen.clear();
        }
        self.chosen.insert(key, face);
        face
    }
    fn number(&mut self, found: &QueryFont, style: &Style) -> Option<usize> {
        let wanted = [style.bold, style.italic];
        let key = (found.blob.id(), found.index, found.family.0, wanted);
        if let Some(&number) = self.numbers.get(&key) {
            return Some(number);
        }
        self.faces.push(Face::new(found)?);
        self.numbers.insert(key, self.faces.len() - 1);
        Some(self.faces.len() - 1)
    }

    fn place(&mut self, face: usize, glyph: u32) -> Option<Placed> {
        if let Some(placed) = self.placed.get(&(face, glyph)) {
            return *placed;
        }
        let outline = self.faces[face].outline(glyph);
        let placed = outline.and_then(|o| self.atlas.add(&o, self.faces[face].bolder));
        if self.placed.len() < KNOWN {
            self.placed.insert((face, glyph), placed);
        }
        placed
    }

    /// One character, or None if no font has it.
    pub fn glyph(&mut self, style: &Style, c: char) -> Option<Glyph> {
        let face = self.face(style, c)?;
        let glyph = self.faces[face].font.charmap().map_unicode(c)?;
        let advance = ShaperFont::new(&self.faces[face].font).glyph_h_advance(glyph);
        Some(Glyph {
            advance: advance as f32 / self.faces[face].em,
            ascent: self.faces[face].ascent,
            descent: self.faces[face].descent,
            placed: self.place(face, glyph.to_u32()),
        })
    }

    /// A horizontal line. None when nothing can be shaped, or when a line that
    /// is to run to the left has only letters that run to the right.
    pub fn line(&mut self, style: &Style, text: &str, to_the_right: bool) -> Option<Line> {
        let text = printable(text);
        let base = if to_the_right {
            Level::ltr()
        } else {
            Level::rtl()
        };
        let bidi = ParagraphBidiInfo::new(&text, Some(base));
        let backwards = |level: &Level| level.is_rtl();
        if !to_the_right && !self.runs_left(&text) {
            return None;
        }
        let main = self.face(style, 'A').or_else(|| self.face(style, ' '))?;
        let mut line = Line {
            ascent: self.faces[main].ascent,
            descent: self.faces[main].descent,
            ..Default::default()
        };
        if text.is_empty() {
            return Some(line);
        }
        let (levels, parts) = bidi.visual_runs(0..text.len());
        for part in parts {
            let left = levels.get(part.start).is_some_and(backwards);
            let mut runs = self.runs(style, &text, part, main);
            if left {
                runs.reverse();
            }
            for run in runs {
                self.shape(style, &text, &run, left, &mut line)?;
            }
        }
        if !to_the_right {
            for glyph in &mut line.glyphs {
                glyph.left -= line.advance;
                glyph.right -= line.advance;
            }
        }
        Some(line)
    }
    fn runs_left(&self, text: &str) -> bool {
        ParagraphBidiInfo::new(text, Some(Level::ltr())).has_rtl()
    }

    /// A vertical line of upright characters, one em each, about its axis.
    pub fn column(&mut self, style: &Style, text: &str, down: bool) -> Option<Line> {
        let text = printable(text);
        let main = self.face(style, 'A').or_else(|| self.face(style, ' '))?;
        let mut line = Line {
            ascent: 0.5,
            descent: -0.5,
            ..Default::default()
        };
        // An em around the middle of the letters.
        let baseline = (self.faces[main].ascent + self.faces[main].descent) / 2. + 0.5;
        for cluster in text.graphemes(true) {
            let mut cell = Line::default();
            for run in self.runs(style, cluster, 0..cluster.len(), main) {
                self.shape(style, cluster, &run, false, &mut cell)?;
            }
            let y = if down {
                -line.advance - baseline
            } else {
                line.advance + 1. - baseline
            };
            for glyph in &cell.glyphs {
                line.glyphs.push(moved(*glyph, [-cell.advance / 2., y]));
            }
            line.advance += 1.;
        }
        Some(line)
    }

    // The parts of a text in one direction that have a font and a script.
    fn runs(&mut self, style: &Style, text: &str, part: Range<usize>, main: usize) -> Vec<Run> {
        let mut runs: Vec<Run> = Vec::new();
        for (at, cluster) in text[part.clone()].grapheme_indices(true) {
            let base = cluster.chars().next().unwrap_or(' ');
            let from = part.start + at;
            let to = from + cluster.len();
            let script = cluster.chars().map(|c| c.script());
            let mut script = script.filter(|s| !matches!(s, Script::Common | Script::Inherited));
            let script = script.next();
            let last = runs.last_mut();
            // Spaces and punctuation stay in the font around them.
            let kept = last.as_ref().map(|run| run.face);
            let kept = kept.filter(|&f| script.is_none() && self.faces[f].covers(cluster));
            let face = kept.or_else(|| self.face(style, base)).unwrap_or(main);
            match runs.last_mut() {
                Some(run)
                    if run.face == face
                        && script
                            .is_none_or(|s| s == run.script || run.script == Script::Common) =>
                {
                    run.text.end = to;
                    run.script = script.unwrap_or(run.script);
                }
                _ => runs.push(Run {
                    text: from..to,
                    face,
                    script: script.unwrap_or(Script::Common),
                }),
            }
        }
        runs
    }

    fn shape(
        &mut self,
        style: &Style,
        text: &str,
        run: &Run,
        left: bool,
        line: &mut Line,
    ) -> Option<()> {
        let mut buffer = std::mem::take(&mut self.buffer);
        buffer.reset();
        buffer.set_pre_context(&text[..run.text.start]);
        buffer.push_str(&text[run.text.clone()]);
        buffer.set_post_context(&text[run.text.end..]);
        buffer.set_direction(if left {
            Direction::RightToLeft
        } else {
            Direction::LeftToRight
        });
        if run.script != Script::Common {
            let tag = harfrust::Tag::new(&tag(run.script));
            buffer.set_script(harfrust::Script::from_iso15924_tag(tag));
        }
        buffer.set_language(harfrust::Language::new(&style.language));
        let font = ShaperFont::new(&self.faces[run.face].font);
        harfrust::shape(&font, &mut buffer, ShapeOptions::new()).ok()?;
        let em = self.faces[run.face].em;
        for (info, position) in buffer.glyph_infos().iter().zip(buffer.glyph_positions()) {
            let offset = [
                line.advance + position.x_offset as f32 / em,
                position.y_offset as f32 / em,
            ];
            if let Some(glyph) = self.place(run.face, info.glyph_id) {
                line.glyphs.push(moved(glyph, offset));
            }
            line.advance += position.x_advance as f32 / em;
        }
        self.buffer = buffer;
        Some(())
    }
}

impl Face {
    fn covers(&self, text: &str) -> bool {
        let map = self.font.charmap();
        text.chars().all(|c| map.map_unicode(c).is_some())
    }
}

// Color fonts have glyphs without outlines, which cannot be drawn in ink.
fn has_glyph(font: &QueryFont, c: char) -> bool {
    let Some(glyph) = font.charmap().and_then(|map| map.map(c)) else {
        return false;
    };
    glyph != 0
        && (c.is_whitespace()
            || skrifa::FontRef::from_index(font.blob.as_ref(), font.index)
                .is_ok_and(|font| font.outline_glyphs().get(GlyphId::new(glyph)).is_some()))
}

fn tag(script: Script) -> [u8; 4] {
    script.as_iso15924_tag().to_be_bytes()
}

fn moved(glyph: Placed, by: [f32; 2]) -> Placed {
    Placed {
        left: glyph.left + by[0],
        right: glyph.right + by[0],
        bottom: glyph.bottom + by[1],
        top: glyph.top + by[1],
        ..glyph
    }
}

// A line of Text is one line, whatever it holds.
fn printable(text: &str) -> String {
    let text = &text[..text.floor_char_boundary(LONGEST)];
    let control = |c: char| c.is_control() || matches!(c, '\u{2028}' | '\u{2029}');
    text.chars()
        .map(|c| if control(c) { ' ' } else { c })
        .collect()
}
