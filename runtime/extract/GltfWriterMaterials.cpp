#include "gltf/GltfWriterDetail.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string_view>

namespace x3d::runtime::extract::gltf_detail {

namespace {

constexpr int kRepeat = 10497, kMirroredRepeat = 33648, kClampToEdge = 33071;

int intern(std::vector<std::string> &list, const std::string &value) {
  auto it = std::find(list.begin(), list.end(), value);
  if (it == list.end()) it = list.insert(list.end(), value);
  return static_cast<int>(it - list.begin());
}

// TextureProperties filters as sampler members (18.4.9). DEFAULT and FASTEST
// leave the choice to the viewer, as glTF does when the member is absent.
std::string filterMembers(const ExtendedSamplerParams &s) {
  int mag = 0, min = 0;
  switch (s.magnificationFilter) {
    case MagFilter::NearestPixel: mag = 9728; break;
    case MagFilter::AvgPixel:
    case MagFilter::Nicest: mag = 9729; break;
    case MagFilter::Default:
    case MagFilter::Fastest: break;
  }
  switch (s.minificationFilter) {
    case MinFilter::NearestPixel: min = 9728; break;
    case MinFilter::AvgPixel: min = 9729; break;
    case MinFilter::NearestPixelNearestMipmap: min = 9984; break;
    case MinFilter::AvgPixelNearestMipmap: min = 9985; break;
    case MinFilter::NearestPixelAvgMipmap: min = 9986; break;
    case MinFilter::AvgPixelAvgMipmap:
    case MinFilter::Nicest: min = 9987; break;
    case MinFilter::Default:
    case MinFilter::Fastest: break;
  }
  std::string out;
  if (mag) out += "\"magFilter\":" + std::to_string(mag) + ",";
  if (min) out += "\"minFilter\":" + std::to_string(min) + ",";
  return out;
}

// Percent-encode what RFC 3986 allows nowhere in a URI. Existing escapes and
// non-ASCII characters (glTF allows IRIs) stay as authored.
std::string escapeUri(const std::string &url) {
  static constexpr std::string_view kNotAllowed = " \"<>\\^`{|}";
  const auto hex = [&](std::size_t i) {
    return i < url.size() && std::isxdigit(static_cast<unsigned char>(url[i]));
  };
  std::string out;
  for (std::size_t i = 0; i < url.size(); ++i) {
    const unsigned char c = static_cast<unsigned char>(url[i]);
    if (c < 0x20 || c == 0x7F || kNotAllowed.find(url[i]) != std::string_view::npos ||
        (c == '%' && !(hex(i + 1) && hex(i + 2)))) {
      static constexpr char kHex[] = "0123456789ABCDEF";
      out += '%';
      out += kHex[c >> 4];
      out += kHex[c & 15];
    } else {
      out += url[i];
    }
  }
  return out;
}

bool coreImageUrl(const std::string &url) {
  std::string path = url.substr(0, url.find_first_of("?#"));
  std::transform(path.begin(), path.end(), path.begin(),
                 [](unsigned char c) { return std::tolower(c); });
  return path.ends_with(".png") || path.ends_with(".jpg") || path.ends_with(".jpeg");
}

// ---- a minimal PNG encoder (stored, i.e. uncompressed, deflate blocks) ----

std::uint32_t crc32(const unsigned char *data, std::size_t n,
                    std::uint32_t crc = 0) {
  static const auto table = [] {
    std::array<std::uint32_t, 256> t{};
    for (std::uint32_t i = 0; i < 256; ++i) {
      std::uint32_t c = i;
      for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      t[i] = c;
    }
    return t;
  }();
  crc = ~crc;
  for (std::size_t i = 0; i < n; ++i) crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
  return ~crc;
}

void be32(std::string &out, std::uint32_t v) {
  for (int shift = 24; shift >= 0; shift -= 8)
    out += static_cast<char>((v >> shift) & 0xFF);
}

void pngChunk(std::string &out, const char *type, const std::string &body) {
  be32(out, static_cast<std::uint32_t>(body.size()));
  const std::string tagged = std::string(type, 4) + body;
  out += tagged;
  be32(out, crc32(reinterpret_cast<const unsigned char *>(tagged.data()),
                  tagged.size()));
}

// `pixels` holds height rows of width*components bytes, bottom row first (the
// X3D and TexturePixels convention); PNG wants the top row first. Returns ""
// when the dimensions and the data do not agree.
std::string encodePng(std::size_t width, std::size_t height, int components,
                      const unsigned char *pixels, std::size_t size) {
  if (width == 0 || height == 0 || components < 1 || components > 4 ||
      width > 0x7FFFFFFFu || height > 0x7FFFFFFFu)
    return {};
  const std::size_t stride = width * static_cast<std::size_t>(components);
  if (size / stride < height) return {};

  std::string raw; // filter byte 0 + row, top row first
  raw.reserve((stride + 1) * height);
  for (std::size_t y = height; y-- > 0;) {
    raw += '\0';
    raw.append(reinterpret_cast<const char *>(pixels + y * stride), stride);
  }
  std::string z = "\x78\x01"; // zlib header, no compression
  std::uint32_t a = 1, b = 0;  // adler32
  for (unsigned char c : raw) {
    a = (a + c) % 65521u;
    b = (b + a) % 65521u;
  }
  for (std::size_t at = 0; at < raw.size();) {
    const std::size_t n = std::min<std::size_t>(65535, raw.size() - at);
    z += static_cast<char>(at + n == raw.size() ? 1 : 0);
    z += static_cast<char>(n & 0xFF);
    z += static_cast<char>(n >> 8);
    z += static_cast<char>(~n & 0xFF);
    z += static_cast<char>((~n >> 8) & 0xFF);
    z.append(raw, at, n);
    at += n;
  }
  be32(z, (b << 16) | a);

  static const int colorType[] = {0, 0, 4, 2, 6}; // grey, grey+a, rgb, rgba
  std::string ihdr;
  be32(ihdr, static_cast<std::uint32_t>(width));
  be32(ihdr, static_cast<std::uint32_t>(height));
  ihdr += '\x08';
  ihdr += static_cast<char>(colorType[components]);
  ihdr.append(3, '\0'); // deflate, adaptive filtering, no interlace
  std::string png("\x89PNG\r\n\x1a\n", 8);
  pngChunk(png, "IHDR", ihdr);
  pngChunk(png, "IDAT", z);
  pngChunk(png, "IEND", {});
  return png;
}

} // namespace

int Writer::imageFor(const TextureRef &ref) {
  if (ref.source == TextureRef::Source::Inline) {
    const SFImage &img = ref.inlinePixels;
    if (img.width <= 0 || img.height <= 0) return -1;
    return embed(encodePng(static_cast<std::size_t>(img.width),
                           static_cast<std::size_t>(img.height),
                           img.numComponents, img.data.data(), img.data.size()));
  }
  if (ref.source != TextureRef::Source::Url) return -1;

  const std::string *external = nullptr;
  // Keep original encoded bytes when available. With several candidates
  // the resolver already chose the first usable one in authored order.
  const auto &pixels = ref.resolvedPixels;
  if (ref.url.size() == 1 && pixels.ready() && coreImageUrl(ref.url.front())) {
    const int image = embedFile(ref.url.front(), ref.baseUrl);
    if (image >= 0) return image;
  }
  if (pixels.ready() && pixels.pixels && pixels.pixels->layers == 1) {
    const TexturePixels &px = *pixels.pixels;
    const auto cached = decodedImages_.find(&px);
    if (cached != decodedImages_.end()) return cached->second;
    const int image = embed(encodePng(px.width, px.height, 4, px.rgba.data(), px.rgba.size()));
    if (image >= 0) {
      decodedImages_.emplace(&px, image);
      return image;
    }
  }
  for (const std::string &url : ref.url) {
    if (!coreImageUrl(url)) continue;
    if (!external) external = &url;
    const int image = embedFile(url, ref.baseUrl);
    if (image >= 0) return image;
  }
  if (!external) return -1;
  ++report_.externalImages;
  const std::size_t known = images_.size();
  const int image = intern(images_, "{\"uri\":" + quote(escapeUri(*external)) + "}");
  if (images_.size() > known) report_.externalImageUrls.push_back(*external);
  return image;
}

// A textureInfo object for `ref`, or "" (counted) when it cannot be written.
std::string Writer::textureInfo(const TextureRef &ref, const MeshAccessors &acc,
                                const std::string &extra) {
  const int image = !ref.hasTexCoordGen && !acc.texcoords.empty()
                        ? imageFor(ref) : -1;
  if (image < 0) {
    ++report_.droppedTextures;
    return {};
  }
  // glTF has REPEAT, MIRRORED_REPEAT and CLAMP_TO_EDGE; the X3D clamp modes
  // all map to CLAMP_TO_EDGE.
  const auto wrap = [](bool repeat, BoundaryMode mode) {
    return !repeat ? kClampToEdge : mode == BoundaryMode::MirroredRepeat ? kMirroredRepeat : kRepeat;
  };
  const std::string filters = filterMembers(ref.extSampler);
  const int sampler = intern(
      samplers_,
      "{" + filters + "\"wrapS\":" + std::to_string(wrap(ref.repeatS, ref.extSampler.boundaryModeS)) +
          ",\"wrapT\":" + std::to_string(wrap(ref.repeatT, ref.extSampler.boundaryModeT)) +
          "}");
  const int texture =
      intern(textures_, "{\"sampler\":" + std::to_string(sampler) +
                            ",\"source\":" + std::to_string(image) + "}");
  std::string info = "{\"index\":" + std::to_string(texture);
  if (ref.channel > 0 &&
      static_cast<std::size_t>(ref.channel) < acc.texcoords.size())
    info += ",\"texCoord\":" + std::to_string(ref.channel);
  return info + extra + "}";
}

// Embed the PNG or JPEG file behind `url` through options_.readImage. -1
// when there is no reader, it returns nothing, or the bytes are neither.
int Writer::embedFile(const std::string &url, const std::string &baseUrl) {
  if (!options_.readImage) return -1;
  const std::string key = std::to_string(baseUrl.size()) + ":" + baseUrl + url;
  auto cached = fileImages_.find(key);
  if (cached != fileImages_.end()) return cached->second;
  const std::string bytes = options_.readImage(url, baseUrl);
  int image = -1;
  if (bytes.compare(0, 8, std::string("\x89PNG\r\n\x1a\n", 8)) == 0)
    image = embed(bytes, "image/png");
  else if (bytes.compare(0, 3, "\xFF\xD8\xFF") == 0)
    image = embed(bytes, "image/jpeg");
  fileImages_.emplace(key, image);
  return image;
}

// Store image bytes in the buffer and return the image index; identical
// images are stored once. -1 for an empty (unencodable) image.
int Writer::embed(const std::string &png, const char *mime) {
  if (png.empty()) return -1;
  auto found = embedded_.find(png);
  if (found != embedded_.end()) return found->second;
  const std::size_t offset = appendBinary(png.data(), png.size());
  views_.push_back("{\"buffer\":0,\"byteOffset\":" + std::to_string(offset) +
                   ",\"byteLength\":" + std::to_string(png.size()) + "}");
  images_.push_back("{\"bufferView\":" + std::to_string(views_.size() - 1) +
                    ",\"mimeType\":\"" + mime + "\"}");
  ++report_.embeddedImages;
  return embedded_.emplace(png, static_cast<int>(images_.size()) - 1)
      .first->second;
}

float decodeSrgb(float v) {
  v = std::clamp(v, 0.0f, 1.0f);
  return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
}

bool unlitSurface(const MaterialDesc &m, const MeshData &mesh) {
  return m.model == MaterialModel::Unlit ||
         (mesh.topology != Topology::Triangles &&
          !(mesh.hasNormals && mesh.normals.size() == mesh.positions.size()));
}

int Writer::materialFor(const MaterialDesc &m, const MeshData &mesh,
                        const MeshAccessors &acc, const X3DNode *source) {
  const std::string name = nameMember(source);
  // A material an animation drives gets glTF materials of its own, so a
  // channel aimed at it moves nothing else.
  if (source && !animatedFields_.count(source)) source = nullptr;
  using Slot = TextureRef::Slot;
  if (m.backMaterial) ++report_.droppedBackMaterials;
  const bool unlit = unlitSurface(m, mesh);
  SFColorRGBA base = unlit ? m.unlitGeometryRGBA() : m.toRGBA();
  // A per-vertex Color replaces the material colour (COLOR_0 multiplies
  // baseColorFactor, so the factor's RGB goes to white).
  if (acc.color >= 0) base.r = base.g = base.b = 1.0f;
  // A ColorRGBA node replaces the alpha too (§17.2.2.3).
  bool vertexAlpha = false; // COLOR_0 carries an alpha below 1
  if (acc.color >= 0 && mesh.colorsHaveAlpha) {
    base.a = 1.0f;
    for (const SFColorRGBA &c : mesh.colors) vertexAlpha = vertexAlpha || c.a < 1.0f;
  }
  // glTF factors must lie in [0,1]; the lenient readers keep out-of-range
  // authored colours (validateRanges reports them).
  auto unit = [](float v) { return std::clamp(v, 0.0f, 1.0f); };
  base = {unit(base.r), unit(base.g), unit(base.b), unit(base.a)};
  if (unlit) base = {decodeSrgb(base.r), decodeSrgb(base.g), decodeSrgb(base.b), base.a};
  double metallic = 0.0, roughness = 1.0;
  if (m.model == MaterialModel::Physical) {
    metallic = unit(m.physical.metallic);
    roughness = unit(m.physical.roughness);
  } else if (m.model == MaterialModel::Phong) {
    // Blinn-Phong exponent (shininess * 128) to perceptual roughness.
    const double exponent = std::max(0.0, double(m.phong.shininess)) * 128.0;
    roughness = std::pow(2.0 / (exponent + 2.0), 0.25);
  }

  std::vector<std::string> pbr, fields;
  pbr.push_back("\"baseColorFactor\":" +
                array({base.r, base.g, base.b, base.a}));
  pbr.push_back("\"metallicFactor\":" + num(metallic));
  pbr.push_back("\"roughnessFactor\":" + num(roughness));
  // Each glTF texture property is written at most once: the first texture
  // that maps to it wins and any further one is counted as unmapped.
  std::vector<std::string> written;
  auto slot = [&](std::vector<std::string> &into, const char *key,
                  const TextureRef &ref, const std::string &extra = {}) {
    if (std::find(written.begin(), written.end(), key) != written.end()) {
      ++report_.unmappedTextureSlots;
      return false;
    }
    const std::string info = textureInfo(ref, acc, extra);
    if (info.empty()) return false;
    written.push_back(key);
    into.push_back(std::string("\"") + key + "\":" + info);
    return true;
  };
  const bool phong = m.model == MaterialModel::Phong;
  for (const TextureRef &ref : m.textures) {
    if (unlit) {
      // KHR_materials_unlit shows the base colour, and an unlit X3D
      // surface's colour is its emissive colour and texture: an Appearance
      // with a texture and no Material, or UnlitMaterial.emissiveTexture.
      if (ref.slot == Slot::Emissive)
        slot(pbr, "baseColorTexture", ref);
      else
        ++report_.unmappedTextureSlots; // lighting inputs of an unlit surface
    } else if (ref.slot == Slot::BaseColor ||
               (phong && ref.slot == Slot::Diffuse)) {
      slot(pbr, "baseColorTexture", ref);
    } else if (ref.slot == Slot::Normal) {
      slot(fields, "normalTexture", ref, ",\"scale\":" + num(m.normalScale));
    } else if (ref.slot == Slot::Emissive) {
      slot(fields, "emissiveTexture", ref);
    } else if (ref.slot == Slot::Occlusion) {
      const double strength = phong ? m.phong.occlusionStrength
                                    : m.physical.occlusionStrength;
      slot(fields, "occlusionTexture", ref,
           ",\"strength\":" + num(std::clamp(strength, 0.0, 1.0)));
    } else if (ref.slot == Slot::MetallicRoughness && !phong) {
      slot(pbr, "metallicRoughnessTexture", ref);
    } else {
      ++report_.unmappedTextureSlots; // specular, shininess, ambient
    }
  }
  fields.insert(fields.begin(),
                "\"pbrMetallicRoughness\":{" + join(pbr) + "}");
  if (!unlit) {
    // Both models multiply the emissive texture by the emissive colour, and
    // both default to black.
    const SFColor &e = m.emissive;
    if (e.r != 0 || e.g != 0 || e.b != 0 ||
        fieldAnimated(source, "emissiveColor"))
      fields.push_back("\"emissiveFactor\":" +
                       array({std::clamp(e.r, 0.0f, 1.0f),
                              std::clamp(e.g, 0.0f, 1.0f),
                              std::clamp(e.b, 0.0f, 1.0f)}));
  }
  if (m.alphaMode == AlphaMode::Mask) {
    fields.push_back("\"alphaMode\":\"MASK\"");
    fields.push_back("\"alphaCutoff\":" + num(std::max(0.0f, m.alphaCutoff)));
  } else if (m.alphaMode == AlphaMode::Blend ||
             (m.alphaMode == AlphaMode::Auto &&
              (base.a < 1.0f || vertexAlpha || m.alphaTexture() ||
               fieldAnimated(source, "transparency")))) {
    fields.push_back("\"alphaMode\":\"BLEND\"");
  }
  if (m.doubleSided || !mesh.solid)
    fields.push_back("\"doubleSided\":true");
  if (unlit) {
    fields.push_back("\"extensions\":{\"KHR_materials_unlit\":{}}");
    usesUnlit_ = true;
  }
  const std::string json = "{" + join(fields) + name + "}";
  const auto key = std::make_pair(json, source);
  auto it = materialIndex_.find(key);
  if (it == materialIndex_.end()) {
    materials_.push_back(json);
    const int index = static_cast<int>(materials_.size()) - 1;
    it = materialIndex_.emplace(key, index).first;
    if (source) {
      MaterialStatic st;
      st.unlit = unlit;
      st.vertexColor = acc.color >= 0;
      st.model = m.model;
      st.base = {base.r, base.g, base.b, base.a};
      st.emissive = {unit(m.emissive.r), unit(m.emissive.g), unit(m.emissive.b)};
      st.metallic = float(metallic);
      st.roughness = float(roughness);
      materialStatics_.emplace(index, st);
      materialsBySource_[source].push_back(index);
    }
  }
  return it->second;
}

} // namespace x3d::runtime::extract::gltf_detail
