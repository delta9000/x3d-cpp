//! The browser options of ISO/IEC 19775-1 Table 9.2 that change how a
//! [`WorldView`](crate::world_view::WorldView) draws.
use crate::ffi::*;
use wgpu::{Device, Features};
use x3d::Shading;

/// The options to give [`x3d::SessionOptions::browser_options`], at the values
/// a view draws with when no Script changes them. `Shading` is among them where
/// the device can draw its `Wireframe`.
pub fn offered(device: &Device) -> Vec<(String, String)> {
    let mut options = vec![
        ("Antialiased", "TRUE"),
        ("QualityWhenMoving", "Same"),
        ("TextureQuality", "Medium"),
    ];
    if device.features().contains(Features::POLYGON_MODE_LINE) {
        options.push(("Shading", "Phong"));
    }
    let owned = |(name, value): (&str, &str)| (name.into(), value.into());
    options.into_iter().map(owned).collect()
}

/// The filters of an ImageTexture or PixelTexture that leaves them to the
/// browser. Those that a TextureProperties names stay. A movie and a rendered
/// image change every frame without new mipmaps, and are always at `Medium`.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub enum Textures {
    /// The nearest texel.
    Low,
    /// The four nearest texels.
    #[default]
    Medium,
    /// Mipmaps, and up to 16 samples along a slanted surface.
    High,
}
impl Textures {
    pub(crate) fn filter(self, t: &mut x3d_texture_data) {
        if !matches!(t.source, X3D_TEXTURE_SOURCE_URL | X3D_TEXTURE_SOURCE_PIXELS) {
            return;
        }
        match self {
            Self::Medium => {}
            Self::Low => {
                if t.mag_filter == X3D_MAG_DEFAULT {
                    t.mag_filter = X3D_MAG_NEAREST_PIXEL;
                }
                if t.min_filter == X3D_MIN_DEFAULT {
                    t.min_filter = X3D_MIN_NEAREST_PIXEL;
                }
            }
            Self::High => {
                if t.min_filter == X3D_MIN_DEFAULT {
                    t.min_filter = X3D_MIN_AVG_PIXEL_AVG_MIPMAP;
                    t.generate_mipmaps = 1;
                    t.anisotropic_degree = t.anisotropic_degree.max(16.);
                }
            }
        }
    }
}

/// The options as the world has them now. One that was not offered is at its
/// default.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Drawing {
    pub antialiased: bool,
    /// `Flat` gives each triangle one normal, whatever the shape's own are.
    /// Light is worked out for each pixel, so `Gouraud` is drawn as `Phong` and
    /// not told apart here.
    pub shading: Shading,
    pub textures: Textures,
    /// The part of the picture's width and height that is drawn while the
    /// camera moves.
    pub moving: f32,
}
impl Default for Drawing {
    fn default() -> Self {
        Self {
            antialiased: true,
            shading: Shading::Phong,
            textures: Textures::Medium,
            moving: 1.,
        }
    }
}
impl Drawing {
    pub fn of(world: &x3d::Session) -> Self {
        let is = |name, value| world.browser_option(name).is_ok_and(|v| v == value);
        Self {
            antialiased: !is("Antialiased", "FALSE"),
            shading: if is("Shading", "Wireframe") {
                Shading::Wireframe
            } else if is("Shading", "Flat") {
                Shading::Flat
            } else {
                Shading::Phong
            },
            textures: if is("TextureQuality", "Low") {
                Textures::Low
            } else if is("TextureQuality", "High") {
                Textures::High
            } else {
                Textures::Medium
            },
            moving: if is("QualityWhenMoving", "Low") {
                0.5
            } else if is("QualityWhenMoving", "Medium") {
                0.75
            } else {
                1.
            },
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn named_filters_stay() {
        // SAFETY: the struct is plain data, and zeros are values of all its fields.
        let mut t: x3d_texture_data = unsafe { std::mem::zeroed() };
        t.source = X3D_TEXTURE_SOURCE_PIXELS;
        t.mag_filter = X3D_MAG_DEFAULT;
        t.min_filter = X3D_MIN_DEFAULT;
        t.anisotropic_degree = 1.;
        let filtered = |quality: Textures, mut t: x3d_texture_data| {
            quality.filter(&mut t);
            let aniso = t.anisotropic_degree;
            (t.mag_filter, t.min_filter, t.generate_mipmaps, aniso)
        };
        let plain = (X3D_MAG_DEFAULT, X3D_MIN_DEFAULT, 0, 1.);
        let low = (X3D_MAG_NEAREST_PIXEL, X3D_MIN_NEAREST_PIXEL, 0, 1.);
        let high = (X3D_MAG_DEFAULT, X3D_MIN_AVG_PIXEL_AVG_MIPMAP, 1, 16.);
        assert_eq!(filtered(Textures::Medium, t), plain);
        assert_eq!(filtered(Textures::Low, t), low);
        assert_eq!(filtered(Textures::High, t), high);

        for source in [
            X3D_TEXTURE_SOURCE_MOVIE,
            X3D_TEXTURE_SOURCE_RENDERED,
            X3D_TEXTURE_SOURCE_CUBE,
        ] {
            for quality in [Textures::Low, Textures::High] {
                let t = x3d_texture_data { source, ..t };
                assert_eq!(filtered(quality, t), plain);
            }
        }
        t.mag_filter = X3D_MAG_AVG_PIXEL;
        t.min_filter = X3D_MIN_AVG_PIXEL;
        let named = (X3D_MAG_AVG_PIXEL, X3D_MIN_AVG_PIXEL, 0, 1.);
        for quality in [Textures::Low, Textures::High] {
            assert_eq!(filtered(quality, t), named);
        }
    }
}
