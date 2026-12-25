// The feed supplies bottom-up RGBA or URL candidates. Confine external
// reads to the content root, including after symlink resolution.
use crate::{decoding::*, feed::*, ffi::*, gpu::*, movies::Player};
use anyhow::{Result, ensure};
use std::{
    cell::RefCell,
    collections::HashMap,
    ffi::CStr,
    hash::{BuildHasher, RandomState},
    io::Cursor,
    sync::{Arc, LazyLock, Weak},
};
use wgpu::{BindingResource::TextureView, CommandEncoder, Texture};
pub const FACES: [usize; 6] = [0, 1, 3, 2, 4, 5];
pub struct Image {
    pub w: u32,
    pub h: u32,
    pub d: u32,
    pub data: Vec<u8>,
    /// Some pixel is not opaque.
    pub alpha: bool,
    /// The source image has an alpha channel.
    pub channel: bool,
    pub components: u32,
    /// The movie it is a picture of, and the picture's time.
    pub(crate) movie: Option<(Arc<Player>, f64)>,
}
impl Image {
    /// Has a texture that was given this picture show the ones after it.
    pub(crate) fn keep_playing(&self, g: &Gpu, texture: &Arc<Texture>, origin: [u32; 3]) {
        if let Some((movie, time)) = &self.movie {
            movie.follow(g, texture, origin, *time);
        }
    }
}

fn translucent(rgba: &[u8]) -> bool {
    rgba.as_chunks::<4>().0.iter().any(|p| p[3] < 255)
}

/// The voxels of a volume file.
fn voxels(bytes: &[u8], limit: u32) -> Option<Image> {
    let mut handle = std::ptr::null_mut();
    // SAFETY: the library reads the bytes during the call only.
    if unsafe { x3d_voxels_decode(bytes.as_ptr(), bytes.len(), &mut handle) }
        != X3D_OK as x3d_status
    {
        return None;
    }
    let mut v = x3d_voxel_data::default();
    // SAFETY: the view lasts until the handle is freed, after the copy.
    let data = unsafe {
        let status = x3d_voxels_view(handle, &mut v, size_of_val(&v));
        let size = [v.width, v.height, v.depth, 4].map(|n| n as usize);
        let fits = status == X3D_OK as x3d_status && v.width <= limit && v.height <= limit;
        let data = fits.then(|| std::slice::from_raw_parts(v.rgba, size.iter().product()).to_vec());
        x3d_voxels_free(handle);
        data?
    };
    let channel = matches!(v.components, 2 | 4);
    Some(Image {
        w: v.width,
        h: v.height,
        d: v.depth,
        alpha: channel && translucent(&data),
        channel,
        data,
        components: v.components,
        movie: None,
    })
}

pub(crate) fn decode(bytes: &[u8], limit: u32) -> Option<Image> {
    // The image crate knows a DDS file, but does not read it here.
    if bytes.starts_with(b"DDS ") || image::guess_format(bytes).is_err() {
        return voxels(bytes, limit);
    }
    let mut reader = image::ImageReader::new(Cursor::new(bytes))
        .with_guessed_format()
        .ok()?;
    let mut limits = image::Limits::default();
    limits.max_image_width = Some(limit);
    limits.max_image_height = Some(limit);
    reader.limits(limits);
    let im = reader.decode().ok()?;
    let (w, h) = (im.width(), im.height());
    if w == 0 || h == 0 || w as u64 * h as u64 > 1 << 28 {
        return None;
    }
    let channel = im.color().has_alpha();
    let mut im = im.into_rgba8();
    image::imageops::flip_vertical_in_place(&mut im);
    Some(Image {
        w,
        h,
        d: 1,
        alpha: channel && translucent(&im),
        channel,
        data: im.into_raw(),
        components: 4,
        movie: None,
    })
}

fn dds_cube(bytes: &[u8], limit: u32) -> Option<Image> {
    let mut decoder = dds::Decoder::new(Cursor::new(bytes)).ok()?;
    let faces = match decoder.layout().texture_array()?.kind() {
        dds::TextureArrayKind::Textures => return None,
        dds::TextureArrayKind::CubeMaps => dds::CubeMapFaces::ALL,
        dds::TextureArrayKind::PartialCubeMap(mask) => mask,
    }
    .bits();
    let size = decoder.main_size();
    let (w, h) = (size.width, size.height);
    if w > limit || h > limit || size.pixels() * 24 > 1 << 30 || faces == 0 {
        return None;
    }
    let n = (w * h * 4) as usize;
    let mut data = vec![255; 6 * n];
    // DDS +X,-X,+Y,-Y,+Z,-Z -> front,back,right,left,top,bottom.
    for (i, k) in [2, 3, 4, 5, 0, 1].into_iter().enumerate() {
        if faces & (1 << i) == 0 {
            continue;
        }
        let layer = &mut data[k * n..(k + 1) * n];
        decoder
            .read_surface(dds::ImageViewMut::new(
                layer,
                size,
                dds::ColorFormat::RGBA_U8,
            )?)
            .ok()?;
        decoder.skip_mipmaps().ok()?;
        flip(layer, w, h);
    }
    Some(Image {
        w,
        h,
        d: 6,
        data,
        alpha: false,
        channel: false,
        components: 4,
        movie: None,
    })
}
fn flip(data: &mut [u8], w: u32, h: u32) {
    let row = w as usize * 4;
    let (a, b) = data.split_at_mut(h as usize / 2 * row);
    for (x, y) in a.chunks_exact_mut(row).zip(b.rchunks_exact_mut(row)) {
        x.swap_with_slice(y);
    }
}
pub unsafe fn string(p: *const std::ffi::c_char) -> String {
    if p.is_null() {
        String::new()
    } else {
        unsafe { CStr::from_ptr(p) }.to_string_lossy().into_owned()
    }
}
// SAFETY: t and its borrowed streams belong to a live material,
// environment, projector, or volume handle.
pub unsafe fn image(s: &Session, t: &x3d_texture_data, limit: u32) -> Option<Image> {
    unsafe { find(s, t, limit, false) }
}
/// As `image`, but a session that decodes in the background answers None and
/// has the item that is being read wait for the file.
// SAFETY: as `image`.
pub unsafe fn image_or_wait(s: &Session, t: &x3d_texture_data, limit: u32) -> Option<Image> {
    // A refreshed image shows its old picture until the new one is there.
    let background = s.decoder.background.get() && t.refresh == 0;
    unsafe { find(s, t, limit, background) }
}
unsafe fn find(s: &Session, t: &x3d_texture_data, limit: u32, background: bool) -> Option<Image> {
    let (w, h, d) = (t.width, t.height, t.depth.max(1));
    let cube = t.source == X3D_TEXTURE_SOURCE_CUBE;
    if !t.rgba.is_null() && w != 0 && h != 0 {
        if w > limit || h > limit || (w as u64 * h as u64).checked_mul(d as u64)? > 1 << 28 {
            return None;
        }
        let mut data = unsafe { slice(t, t.rgba, (w * h * d * 4) as usize) }.to_vec();
        let alpha = match t.components {
            1 | 3 => false,
            _ => translucent(&data),
        };
        if cube && d == 6 {
            let n = (w * h * 4) as usize;
            let (a, b) = data.split_at_mut(n * 3);
            a[n * 2..].swap_with_slice(&mut b[..n]);
        }
        return Some(Image {
            w,
            h,
            d,
            data,
            alpha,
            channel: matches!(t.components, 2 | 4),
            components: if t.components == 0 { 4 } else { t.components },
            movie: None,
        });
    }
    if t.movie != 0 {
        return s.movies.image(t.movie, limit);
    }
    let base = unsafe { string(t.base_url) };
    for url in unsafe { slice(t, t.urls, t.url_count) } {
        let Ok(name) = std::str::from_utf8(unsafe { slice(t, url.data.cast::<u8>(), url.size) })
        else {
            continue;
        };
        let read = || s.asset(&base, name, t.refresh);
        if background && !cube {
            let name = Name {
                base: base.clone(),
                url: name.to_owned(),
                generation: t.refresh_generation as _,
            };
            match s.decoder.find(name, limit, read) {
                Found::Image(im) => return Some(im),
                // The next url counts only once this one has failed.
                Found::Decoding => return None,
                Found::Nothing => continue,
            }
        }
        let bytes = match read() {
            Asset::Ready(bytes) | Asset::Old(bytes) => bytes,
            Asset::Pending => return None,
            Asset::Failed => continue,
        };
        if cube && bytes.starts_with(b"DDS ") {
            if let Some(im) = dds_cube(&bytes, limit) {
                return Some(im);
            }
            if dds::Decoder::new(Cursor::new(&bytes)).is_ok_and(|d| !d.layout().is_cube_map()) {
                return None;
            }
        } else if let Some(im) = decode(&bytes, limit) {
            return (!cube).then_some(im);
        }
    }
    None
}
/// A decoded material image on one device. Every material that names the
/// same image shares it, and it is freed with the last of them.
pub struct Shared {
    pub texture: Arc<Texture>,
    /// Some pixel is not opaque.
    pub alpha: bool,
    /// The source image has an alpha channel.
    pub channel: bool,
    /// Width, height and depth of the decoded image, before volume stacking.
    pub size: [u32; 3],
    /// Face rectangles of a cube map composed from stages.
    pub rects: Vec<[f32; 4]>,
}

#[derive(Default)]
pub struct Images(RefCell<HashMap<Vec<u8>, Weak<Shared>>>);
impl Images {
    /// The live image under `key`, or a new one from `load`, which reads `s`.
    /// An image from before a refresh is not kept for others.
    pub fn get(
        &self,
        s: &Session,
        key: Vec<u8>,
        load: impl FnOnce() -> Result<Option<Shared>>,
    ) -> Result<Option<Arc<Shared>>> {
        if let Some(found) = self.0.borrow().get(&key).and_then(Weak::upgrade) {
            return Ok(Some(found));
        }
        s.take_old_image();
        let Some(loaded) = load()? else {
            return Ok(None);
        };
        let loaded = Arc::new(loaded);
        if s.take_old_image() {
            return Ok(Some(loaded));
        }
        let mut entries = self.0.borrow_mut();
        entries.retain(|_, entry| entry.strong_count() > 0);
        entries.insert(key, Arc::downgrade(&loaded));
        Ok(Some(loaded))
    }
    #[cfg(test)]
    pub fn live(&self) -> usize {
        let entries = self.0.borrow();
        entries.values().filter(|e| e.strong_count() > 0).count()
    }
}

pub fn field(key: &mut Vec<u8>, bytes: &[u8]) {
    key.extend_from_slice(&bytes.len().to_le_bytes());
    key.extend_from_slice(bytes);
}

/// Append what identifies the pixels of `t`: inline pixels by content,
/// files by URL and the node's reload count (§9.3.2), without reading them, and
/// a movie by the one that is open.
// SAFETY: as `image`.
pub unsafe fn identify(s: &Session, key: &mut Vec<u8>, t: &x3d_texture_data) {
    field(key, &t.source.to_le_bytes());
    if t.movie != 0 {
        field(key, &s.movies.identity(t.movie).to_le_bytes());
    } else if !t.rgba.is_null() && t.width != 0 && t.height != 0 {
        let size = [t.width, t.height, t.depth.max(1), t.components];
        for n in size {
            key.extend_from_slice(&n.to_le_bytes());
        }
        let len = size[0] as usize * size[1] as usize * size[2] as usize * 4;
        let pixels = unsafe { slice(t, t.rgba, len) };
        // Two independently keyed hashes stand in for a copy of the pixels.
        static KEYS: LazyLock<[RandomState; 2]> = LazyLock::new(Default::default);
        for state in KEYS.iter() {
            key.extend_from_slice(&state.hash_one(pixels).to_le_bytes());
        }
    } else {
        field(key, unsafe { string(t.base_url) }.as_bytes());
        key.extend_from_slice(&t.refresh_generation.to_le_bytes());
        for url in unsafe { slice(t, t.urls, t.url_count) } {
            field(key, unsafe { slice(t, url.data.cast::<u8>(), url.size) });
        }
    }
}

pub fn mipmaps(g: &Gpu, enc: &mut CommandEncoder, tex: &Texture) {
    for i in 1..tex.mip_level_count() {
        g.fullscreen(
            enc,
            Kind::Mip,
            &level(tex, 0, i),
            &[TextureView(&level(tex, 0, i - 1))],
        );
    }
}
/// Slices that a layer of a volume's texture holds, or None for one too big.
pub fn slices_per_layer([w, h, d]: [u32; 3], limits: &wgpu::Limits) -> Option<u32> {
    let max = limits.max_texture_dimension_2d;
    if w == 0 || h == 0 || d == 0 || w > max || h > max {
        return None;
    }
    let slices = d.min(max / h);
    (d.div_ceil(slices) <= limits.max_texture_array_layers).then_some(slices)
}
/// A volume as its slices stacked bottom to top, in as many layers as they need.
pub fn upload_volume(g: &Gpu, im: &Image, slices: u32) -> Arc<Texture> {
    let (w, h, slice) = (im.w, im.h, (im.w * im.h * 4) as usize);
    let layers = im.d.div_ceil(slices);
    let t = texture(&g.device, [w, h * slices, layers], COLOR, 1, 1);
    for (layer, data) in im.data.chunks(slice * slices as usize).enumerate() {
        let rows = h * (data.len() / slice) as u32;
        write(&g.queue, &t, [0, 0, layer as u32], [w, rows, 1], data);
    }
    Arc::new(t)
}
pub fn upload(g: &Gpu, im: &Image, mip: bool) -> Result<Arc<Texture>> {
    let (w, h, d) = (im.w, im.h, im.d);
    ensure!(
        h <= g.device.limits().max_texture_dimension_2d
            && d <= g.device.limits().max_texture_array_layers,
        "texture exceeds device limits"
    );
    let levels = if mip { w.max(h).ilog2() + 1 } else { 1 };
    let t = Arc::new(texture(&g.device, [w, h, d], COLOR, 1, levels));
    im.keep_playing(g, &t, [0; 3]);
    write(&g.queue, &t, [0; 3], [w, h, d], &im.data);
    if levels > 1 {
        let mut enc = g.device.create_command_encoder(&Default::default());
        mipmaps(g, &mut enc, &t);
        g.queue.submit([enc.finish()]);
    }
    Ok(t)
}
pub fn atlas(g: &Gpu, images: &[Option<Image>]) -> Result<(Arc<Texture>, Vec<[f32; 4]>)> {
    let width = images.iter().flatten().map(|im| im.w).max().unwrap_or(1);
    let height = images.iter().flatten().map(|im| im.h as u64).sum::<u64>();
    ensure!(
        height <= g.device.limits().max_texture_dimension_2d as u64,
        "texture atlas too tall"
    );
    let tex = Arc::new(if height > 0 {
        texture(&g.device, [width, height as u32, 1], COLOR, 1, 1)
    } else {
        g.white.clone()
    });
    let mut row = 0;
    let mut rects = Vec::new();
    for im in images {
        if let Some(im) = im {
            write(&g.queue, &tex, [0, row, 0], [im.w, im.h, 1], &im.data);
            im.keep_playing(g, &tex, [0, row, 0]);
            rects.push([row as f32, im.w as f32, im.h as f32, 1.]);
            row += im.h;
        } else {
            rects.push([0., 1., 1., 0.]);
        }
    }
    Ok((tex, rects))
}
pub fn stacked(slices: &[Option<Image>], limit: u32) -> Option<Image> {
    let first = slices.first()?.as_ref()?;
    let (w, h, d) = (first.w, first.h, slices.len() as u32);
    if h > limit || (w as u64 * h as u64).checked_mul(d as u64)? > 1 << 28 {
        return None;
    }
    let mut data = Vec::with_capacity((w * h * d * 4) as usize);
    for slice in slices {
        let im = slice.as_ref()?;
        for y in 0..h {
            for x in 0..w {
                let off = ((y * im.h / h) * im.w + x * im.w / w) as usize * 4;
                data.extend_from_slice(&im.data[off..off + 4]);
            }
        }
    }
    Some(Image {
        w,
        h,
        d,
        data,
        alpha: false,
        channel: false,
        components: 4,
        movie: None,
    })
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::sync::Mutex;

    // A url counts only once every one before it has failed.
    #[test]
    fn urls_are_asked_for_in_order() -> Result<()> {
        struct Web(Mutex<Vec<String>>, Mutex<bool>);
        impl Assets for Web {
            fn read(&self, _: &str, url: &str, _: u64) -> Asset {
                self.0.lock().unwrap().push(url.to_owned());
                match url {
                    "late.png" if *self.1.lock().unwrap() => Asset::Ready(b"no image".to_vec()),
                    "late.png" => Asset::Pending,
                    _ => Asset::Failed,
                }
            }
        }
        let web = Arc::new(Web(Mutex::default(), Mutex::default()));
        let world = br#"<X3D profile="Core" version="4.1"><Scene/></X3D>"#;
        let world = x3d::Document::parse(world, x3d::NoResolver, Default::default())?;
        let session = Session::attach(world.start(Default::default())?, web.clone());
        let urls = ["gone.png", "late.png", "last.png"].map(|url| x3d_string {
            data: url.as_ptr().cast(),
            size: url.len(),
        });
        let texture = x3d_texture_data {
            urls: urls.as_ptr(),
            url_count: urls.len(),
            ..Default::default()
        };
        let asked = || {
            assert!(unsafe { image_or_wait(&session, &texture, 64) }.is_none());
            std::mem::take(&mut *web.0.lock().unwrap())
        };
        for background in [false, true] {
            session.decoder.background.set(background);
            assert_eq!(asked(), ["gone.png", "late.png"]);
            assert!(session.awaits_images());
        }
        *web.1.lock().unwrap() = true;
        assert_eq!(asked(), ["gone.png", "late.png", "last.png"]);
        Ok(())
    }
}
