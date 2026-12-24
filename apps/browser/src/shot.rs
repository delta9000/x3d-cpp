//! Saves a picture of the world as a PNG file.
use anyhow::{Result, ensure};
use std::{
    fs::{File, OpenOptions},
    io::ErrorKind,
    path::{Path, PathBuf},
    sync::mpsc,
};

/// The picture as it is now. The engine draws over it later, so its copy is
/// made at once, and the returned function waits for the copy and writes it.
pub fn take(
    device: &wgpu::Device,
    queue: &wgpu::Queue,
    picture: &wgpu::TextureView,
) -> impl FnOnce(&Path, &str) -> Result<PathBuf> + Send + 'static {
    let texture = picture.texture();
    let [width, height] = [texture.width(), texture.height()];
    let row = (width * 4).next_multiple_of(wgpu::COPY_BYTES_PER_ROW_ALIGNMENT);
    let buffer = device.create_buffer(&wgpu::BufferDescriptor {
        label: None,
        size: u64::from(row) * u64::from(height),
        usage: wgpu::BufferUsages::COPY_DST | wgpu::BufferUsages::MAP_READ,
        mapped_at_creation: false,
    });
    let mut encoder = device.create_command_encoder(&Default::default());
    encoder.copy_texture_to_buffer(
        texture.as_image_copy(),
        wgpu::TexelCopyBufferInfo {
            buffer: &buffer,
            layout: wgpu::TexelCopyBufferLayout {
                offset: 0,
                bytes_per_row: Some(row),
                rows_per_image: None,
            },
        },
        texture.size(),
    );
    queue.submit([encoder.finish()]);
    let device = device.clone();
    move |folder, title| {
        let (sender, mapped) = mpsc::channel();
        buffer.slice(..).map_async(wgpu::MapMode::Read, move |r| {
            let _ = sender.send(r);
        });
        device.poll(wgpu::PollType::wait_indefinitely())?;
        mapped.recv()??;
        let mut pixels = Vec::with_capacity(width as usize * height as usize * 3);
        for line in (buffer.slice(..).get_mapped_range()?).chunks_exact(row as usize) {
            for pixel in line[..width as usize * 4].as_chunks::<4>().0 {
                pixels.extend_from_slice(&pixel[..3]);
            }
        }
        let image = image::RgbImage::from_raw(width, height, pixels);
        let image = image.ok_or_else(|| anyhow::anyhow!("no picture"))?;
        let (mut file, path) = create(folder, &file_name(title))?;
        image.write_to(&mut file, image::ImageFormat::Png)?;
        Ok(path)
    }
}

// A world chooses its title, so only letters and digits get through.
pub fn file_name(title: &str) -> String {
    let plain = |c: char| if c.is_alphanumeric() { c } else { ' ' };
    let title: String = title.chars().take(60).map(plain).collect();
    let words: Vec<_> = title.split_whitespace().collect();
    if words.is_empty() {
        return "World".into();
    }
    words.join(" ")
}

// A new file with a number after the name where the name is taken.
fn create(folder: &Path, name: &str) -> Result<(File, PathBuf)> {
    std::fs::create_dir_all(folder)?;
    for number in 1.. {
        let path = folder.join(if number == 1 {
            format!("{name}.png")
        } else {
            format!("{name} {number}.png")
        });
        match OpenOptions::new().write(true).create_new(true).open(&path) {
            Ok(file) => return Ok((file, path)),
            Err(error) if error.kind() == ErrorKind::AlreadyExists => ensure!(number < 10_000),
            Err(error) => return Err(anyhow::anyhow!("{}: {error}", path.display())),
        }
    }
    unreachable!()
}

#[cfg(test)]
mod tests {
    #[test]
    fn names_stay_in_the_folder() {
        for (title, name) in [
            ("Test room", "Test room"),
            ("../../.bashrc", "bashrc"),
            ("a/b\0c", "a b c"),
            ("Zürich – 東京", "Zürich 東京"),
            ("..", "World"),
        ] {
            assert_eq!(super::file_name(title), name);
        }
        assert!(super::file_name(&"東".repeat(500)).len() < 200);
    }
}
