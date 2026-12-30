#include "gltf/GltfWriterDetail.hpp"
#include "GeometryFields.hpp"
#include "HAnimSkin.hpp"
#include "Interpolation.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace x3d::runtime::extract::gltf_detail {

// Declare the animations before any item is added: their targets decide
// which Transforms are kept as nodes.
void Writer::setAnimations(const std::vector<GltfAnimation> &animations) {
  animations_ = &animations;
  for (const GltfAnimation &animation : animations)
    for (const GltfAnimationChannel &channel : animation.channels) {
      if (!channel.target) continue;
      animatedFields_[channel.target].insert(channel.field);
      // Nodes whose own glTF node moves: Transforms, viewpoints and lights
      // with a translation/rotation/scale channel, and Transforms whose
      // centre or scaleOrientation moves.
      if ((channel.path != GltfAnimationChannel::Path::Property &&
           channel.path != GltfAnimationChannel::Path::Weights) ||
          channel.field == "center" || channel.field == "scaleOrientation")
        animatedTargets_.insert(channel.target);
    }
}

bool Writer::fieldAnimated(const X3DNode *node, const char *field) const {
  if (!node) return false;
  const auto found = animatedFields_.find(node);
  return found != animatedFields_.end() && found->second.count(field);
}

// The union of the channels' times, each repeated time once per side of
// the jump: (time, right side?).
std::vector<std::pair<float, bool>>
Writer::timeline(const std::vector<const GltfAnimationChannel *> &channels,
                 bool densify) {
  std::vector<float> all;
  std::set<float> jumps;
  for (const GltfAnimationChannel *ch : channels) {
    all.insert(all.end(), ch->times.begin(), ch->times.end());
    for (std::size_t i = 1; i < ch->times.size(); ++i)
      if (ch->times[i] == ch->times[i - 1]) jumps.insert(ch->times[i]);
  }
  std::sort(all.begin(), all.end());
  all.erase(std::unique(all.begin(), all.end()), all.end());
  std::vector<std::pair<float, bool>> out;
  for (std::size_t i = 0; i < all.size(); ++i) {
    out.emplace_back(all[i], false);
    if (jumps.count(all[i])) out.emplace_back(all[i], true);
    if (densify && i + 1 < all.size())
      for (int k = 1; k < kSubsteps; ++k)
        out.emplace_back(all[i] + (all[i + 1] - all[i]) * float(k) / kSubsteps,
                         false);
  }
  return out;
}

// A channel's value at `time` (`right`: after a jump there), linear between
// keys, spherical for quaternions, held before the first and after the last.
void Writer::valueAt(const GltfAnimationChannel &ch, std::size_t width,
                     bool rotation, float time, bool right, float *out) {
  const std::vector<float> &t = ch.times;
  const auto lo = std::lower_bound(t.begin(), t.end(), time);
  const auto hi = std::upper_bound(t.begin(), t.end(), time);
  std::size_t at;
  if (lo != hi) {
    at = static_cast<std::size_t>((right ? hi - 1 : lo) - t.begin());
  } else if (hi == t.begin()) {
    at = 0;
  } else if (hi == t.end()) {
    at = t.size() - 1;
  } else if (ch.step) {
    at = static_cast<std::size_t>(hi - t.begin()) - 1;
  } else {
    const std::size_t i = static_cast<std::size_t>(hi - t.begin()) - 1;
    const float u = (time - t[i]) / (t[i + 1] - t[i]);
    const float *a = &ch.values[i * width], *b = &ch.values[(i + 1) * width];
    if (!rotation) {
      for (std::size_t k = 0; k < width; ++k) out[k] = a[k] + (b[k] - a[k]) * u;
      return;
    }
    const Quat q = slerp(Quat{a[0], a[1], a[2], a[3]}, Quat{b[0], b[1], b[2], b[3]}, u);
    out[0] = float(q.x); out[1] = float(q.y); out[2] = float(q.z); out[3] = float(q.w);
    return;
  }
  for (std::size_t k = 0; k < width; ++k) out[k] = ch.values[at * width + k];
}

// Sample `fn(time, right, out)` over the channels' common timeline.
template <typename Fn>
Writer::Keys Writer::resample(const std::vector<const GltfAnimationChannel *> &channels,
                              std::size_t width, bool rotation, bool densify, Fn fn) {
  Keys keys;
  keys.width = width;
  keys.rotation = rotation;
  keys.step = !channels.empty() &&
              std::all_of(channels.begin(), channels.end(),
                          [](const GltfAnimationChannel *c) { return c->step; });
  std::vector<float> v(width);
  for (const auto &[time, right] : timeline(channels, densify)) {
    fn(time, right, v.data());
    keys.times.push_back(time);
    keys.values.insert(keys.values.end(), v.begin(), v.end());
  }
  return keys;
}

// Write `keys` as a LINEAR (or STEP) sampler of `samplers`; returns its
// index.
int Writer::sampler(Keys keys, std::vector<std::string> &samplers) {
  // glTF wants strictly increasing times; X3D allows a repeated key for a
  // jump. Nudge repeats forward by the smallest float step.
  std::vector<float> &times = keys.times;
  for (std::size_t i = 0; i < times.size(); ++i) {
    if (!std::isfinite(times[i]) || times[i] < 0) times[i] = 0;
    if (i && times[i] <= times[i - 1])
      times[i] = std::nextafter(times[i - 1], std::numeric_limits<float>::max());
  }
  if (keys.rotation) {
    // Unit length, and each key in the hemisphere of the one before.
    for (std::size_t i = 0; i < times.size(); ++i) {
      float *q = &keys.values[i * 4];
      const float len =
          std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
      if (!(len > 1e-12f) || !std::isfinite(len)) {
        q[0] = q[1] = q[2] = 0;
        q[3] = 1;
      } else {
        for (int k = 0; k < 4; ++k) q[k] /= len;
      }
      if (i) {
        const float *p = q - 4;
        if (p[0] * q[0] + p[1] * q[1] + p[2] * q[2] + p[3] * q[3] < 0)
          for (int k = 0; k < 4; ++k) q[k] = -q[k];
      }
    }
  }
  for (float &v : keys.values)
    if (!std::isfinite(v)) v = 0;
  static const char *const kTypes[] = {"", "SCALAR", "VEC2", "VEC3", "VEC4"};
  const int input = floatAccessor(times, 1, "SCALAR", true, 0);
  const int output = floatAccessor(keys.values, static_cast<int>(keys.width),
                                   kTypes[keys.width], false, 0);
  samplers.push_back("{\"input\":" + std::to_string(input) + ",\"output\":" +
                     std::to_string(output) + ",\"interpolation\":\"" +
                     (keys.step ? "STEP" : "LINEAR") + "\"}");
  return static_cast<int>(samplers.size()) - 1;
}

void Writer::nodeChannel(std::vector<std::string> &channels, int sampler, int node,
                         const char *path) {
  channels.push_back("{\"sampler\":" + std::to_string(sampler) +
                     ",\"target\":{\"node\":" + std::to_string(node) +
                     ",\"path\":\"" + path + "\"}}");
  ++report_.animationChannels;
}

void Writer::pointerChannel(std::vector<std::string> &channels, int sampler,
                            const std::string &pointer) {
  channels.push_back(
      "{\"sampler\":" + std::to_string(sampler) +
      ",\"target\":{\"path\":\"pointer\",\"extensions\":{"
      "\"KHR_animation_pointer\":{\"pointer\":" + quote(pointer) + "}}}}");
  ++report_.animationChannels;
  ++report_.pointerChannels;
  usesPointer_ = true;
}

std::string Writer::fieldKey(const GltfAnimationChannel &ch) {
  switch (ch.path) {
    case GltfAnimationChannel::Path::Translation: return "translation";
    case GltfAnimationChannel::Path::Rotation: return "rotation";
    case GltfAnimationChannel::Path::Scale: return "scale";
    case GltfAnimationChannel::Path::Weights: return "weights";
    default: return ch.field;
  }
}

// Translation, rotation, scale, center and scaleOrientation of a node kept
// as glTF nodes (see contentParent for the layout).
void Writer::writeNodeChannels(const X3DNode &target, const FieldChannels &f,
                               std::vector<std::string> &samplers,
                               std::vector<std::string> &channels) {
  const auto instances = targetInstances_.find(&target);
  if (instances == targetInstances_.end()) return;
  auto get = [&](const char *name) -> const GltfAnimationChannel * {
    const auto it = f.find(name);
    return it == f.end() ? nullptr : it->second;
  };
  const GltfAnimationChannel *T = get("translation"), *R = get("rotation"),
                             *S = get("scale"), *C = get("center"),
                             *SO = get("scaleOrientation");
  const SFVec3f c0 = geombounds::getVec3fLenient(target, "center", {0, 0, 0});
  const SFVec3f t0 = geombounds::getVec3fLenient(target, "translation", {0, 0, 0});
  const auto so0 = quaternion(
      geombounds::getField<SFRotation>(target, "scaleOrientation", {0, 0, 1, 0}));
  auto vec3 = [](const GltfAnimationChannel *ch, const SFVec3f &dflt, float time,
                 bool right) {
    std::array<float, 3> v{dflt.x, dflt.y, dflt.z};
    if (ch) valueAt(*ch, 3, false, time, right, v.data());
    return v;
  };
  auto quat = [&](float time, bool right) {
    std::array<float, 4> q{float(so0[0]), float(so0[1]), float(so0[2]),
                           float(so0[3])};
    if (SO) valueAt(*SO, 4, true, time, right, q.data());
    return q;
  };

  int trsT = -1, trsR = -1, scl = -1, soR = -1, tailT = -1, tailR = -1;
  if (T || C) // the trs node's translation is T + centre
    trsT = sampler(resample({T ? T : C, C ? C : T}, 3, false, false,
                            [&](float time, bool right, float *out) {
                              const auto t = vec3(T, t0, time, right);
                              const auto c = vec3(C, c0, time, right);
                              for (int k = 0; k < 3; ++k) out[k] = t[k] + c[k];
                            }),
                   samplers);
  if (R)
    trsR = sampler(resample({R}, 4, true, false,
                            [&](float time, bool right, float *out) {
                              valueAt(*R, 4, true, time, right, out);
                            }),
                   samplers);
  if (S)
    scl = sampler(resample({S}, 3, false, false,
                           [&](float time, bool right, float *out) {
                             valueAt(*S, 3, false, time, right, out);
                           }),
                  samplers);
  if (SO && std::any_of(instances->second.begin(), instances->second.end(),
                        [](const TransformInstance &i) { return i.oriented; })) {
    soR = sampler(resample({SO}, 4, true, false,
                           [&](float time, bool right, float *out) {
                             const auto q = quat(time, right);
                             std::copy(q.begin(), q.end(), out);
                           }),
                  samplers);
    tailR = sampler(resample({SO}, 4, true, false,
                             [&](float time, bool right, float *out) {
                               const auto q = quat(time, right);
                               out[0] = -q[0]; out[1] = -q[1]; out[2] = -q[2];
                               out[3] = q[3];
                             }),
                    samplers);
  }
  // The tail undoes the centre: -C, or SR^-1(-C) under a scaleOrientation
  // (a rotated vector, so densified when SR moves).
  bool anyOriented = false, anyPlain = false;
  for (const TransformInstance &inst : instances->second)
    (inst.oriented ? anyOriented : anyPlain) = true;
  int tailOriented = -1;
  if ((C || SO) && anyOriented)
    tailOriented = sampler(
        resample({C ? C : SO, SO ? SO : C}, 3, false, SO != nullptr,
                 [&](float time, bool right, float *out) {
                   const auto c = vec3(C, c0, time, right);
                   const auto q = quat(time, right);
                   // Rotate -C by the conjugate of q.
                   const Quat inv{-q[0], -q[1], -q[2], q[3]};
                   const Quat r = quatMul(quatMul(inv, Quat{-c[0], -c[1], -c[2], 0}),
                                          Quat{q[0], q[1], q[2], q[3]});
                   out[0] = float(r.x); out[1] = float(r.y); out[2] = float(r.z);
                 }),
        samplers);
  if (C && anyPlain)
    tailT = sampler(resample({C}, 3, false, false,
                             [&](float time, bool right, float *out) {
                               valueAt(*C, 3, false, time, right, out);
                               for (int k = 0; k < 3; ++k) out[k] = -out[k];
                             }),
                    samplers);

  for (const TransformInstance &inst : instances->second) {
    if (trsT >= 0) nodeChannel(channels, trsT, inst.trs, "translation");
    if (trsR >= 0) nodeChannel(channels, trsR, inst.trs, "rotation");
    if (scl >= 0) nodeChannel(channels, scl, inst.scale, "scale");
    if (inst.oriented) {
      if (soR >= 0) nodeChannel(channels, soR, inst.scale, "rotation");
      if (tailR >= 0) nodeChannel(channels, tailR, inst.tail, "rotation");
      if (tailOriented >= 0)
        nodeChannel(channels, tailOriented, inst.tail, "translation");
    } else if (tailT >= 0 && inst.tail != inst.trs) {
      nodeChannel(channels, tailT, inst.tail, "translation");
    }
  }
}

// Material, light and camera properties, through KHR_animation_pointer.
// Returns false when the target has nothing exported to animate.
bool Writer::writePointerChannels(const X3DNode &target, const FieldChannels &f,
                                  std::vector<std::string> &samplers,
                                  std::vector<std::string> &channels) {
  auto get = [&](const char *name) -> const GltfAnimationChannel * {
    const auto it = f.find(name);
    return it == f.end() ? nullptr : it->second;
  };
  auto unit = [](float v) { return std::clamp(v, 0.0f, 1.0f); };
  bool wrote = false;

  if (const auto mats = materialsBySource_.find(&target);
      mats != materialsBySource_.end()) {
    for (int index : mats->second) {
      const MaterialStatic &st = materialStatics_.at(index);
      const std::string at = "/materials/" + std::to_string(index);
      // The base colour: RGB from the lit colour field (or the emissive
      // colour when unlit), alpha from transparency.
      const char *rgbField = st.unlit ? "emissiveColor"
                             : st.model == MaterialModel::Physical ? "baseColor"
                             : st.model == MaterialModel::Unlit ? "emissiveColor"
                                                                  : "diffuseColor";
      const GltfAnimationChannel *rgb = st.vertexColor ? nullptr : get(rgbField);
      const GltfAnimationChannel *tr = get("transparency");
      if (rgb || tr) {
        std::vector<const GltfAnimationChannel *> in;
        if (rgb) in.push_back(rgb);
        if (tr) in.push_back(tr);
        pointerChannel(channels,
                       sampler(resample(in, 4, false, false,
                                        [&](float time, bool right, float *out) {
                                          std::copy(st.base.begin(), st.base.end(), out);
                                          if (rgb) {
                                            valueAt(*rgb, 3, false, time, right, out);
                                            if (st.unlit)
                                              for (int k = 0; k < 3; ++k) out[k] = decodeSrgb(out[k]);
                                          }
                                          float a = 1.0f - st.base[3];
                                          if (tr) valueAt(*tr, 1, false, time, right, &a);
                                          for (int k = 0; k < 3; ++k) out[k] = unit(out[k]);
                                          out[3] = unit(1.0f - a);
                                        }),
                               samplers),
                       at + "/pbrMetallicRoughness/baseColorFactor");
        wrote = true;
      }
      if (const auto *e = get("emissiveColor"); e && !st.unlit &&
                                                 st.model != MaterialModel::Unlit) {
        pointerChannel(channels,
                       sampler(resample({e}, 3, false, false,
                                        [&](float time, bool right, float *out) {
                                          valueAt(*e, 3, false, time, right, out);
                                          for (int k = 0; k < 3; ++k) out[k] = unit(out[k]);
                                        }),
                               samplers),
                       at + "/emissiveFactor");
        wrote = true;
      }
      auto scalar = [&](const GltfAnimationChannel *ch, const char *pointer,
                        float (*map)(float)) {
        if (!ch) return;
        pointerChannel(channels,
                       sampler(resample({ch}, 1, false, false,
                                        [&](float time, bool right, float *out) {
                                          valueAt(*ch, 1, false, time, right, out);
                                          out[0] = map(out[0]);
                                        }),
                               samplers),
                       at + pointer);
        wrote = true;
      };
      if (!st.unlit && st.model == MaterialModel::Physical) {
        scalar(get("metallic"), "/pbrMetallicRoughness/metallicFactor",
               [](float v) { return std::clamp(v, 0.0f, 1.0f); });
        scalar(get("roughness"), "/pbrMetallicRoughness/roughnessFactor",
               [](float v) { return std::clamp(v, 0.0f, 1.0f); });
      } else if (!st.unlit && st.model == MaterialModel::Phong) {
        // Blinn-Phong exponent (shininess * 128) to perceptual roughness,
        // as for the static value.
        scalar(get("shininess"), "/pbrMetallicRoughness/roughnessFactor",
               [](float v) {
                 const double exponent = std::max(0.0, double(v)) * 128.0;
                 return float(std::pow(2.0 / (exponent + 2.0), 0.25));
               });
      }
    }
    return wrote;
  }

  if (const auto lights = lightsByNode_.find(&target);
      lights != lightsByNode_.end()) {
    for (int index : lights->second) {
      const LightStatic &st = lightStatics_[static_cast<std::size_t>(index)];
      const std::string at =
          "/extensions/KHR_lights_punctual/lights/" + std::to_string(index);
      if (const auto *ch = get("color")) {
        pointerChannel(channels,
                       sampler(resample({ch}, 3, false, false,
                                        [&](float time, bool right, float *out) {
                                          valueAt(*ch, 3, false, time, right, out);
                                          for (int k = 0; k < 3; ++k) out[k] = unit(out[k]);
                                        }),
                               samplers),
                       at + "/color");
        wrote = true;
      }
      auto scalar = [&](const GltfAnimationChannel *ch, const std::string &pointer,
                        auto map) {
        if (!ch) return;
        pointerChannel(channels,
                       sampler(resample({ch}, 1, false, false,
                                        [&](float time, bool right, float *out) {
                                          valueAt(*ch, 1, false, time, right, out);
                                          out[0] = map(out[0]);
                                        }),
                               samplers),
                       pointer);
        wrote = true;
      };
      scalar(get("intensity"), at + "/intensity",
             [](float v) { return std::max(0.0f, v); });
      if (st.type != LightDesc::Type::Directional)
        scalar(get("radius"), at + "/range",
               [](float v) { return std::max(v, kMinRange); });
      if (st.type == LightDesc::Type::Spot) {
        // glTF: 0 <= inner < outer <= pi/2, so the two clamp together.
        const auto *beam = get("beamWidth");
        const auto *cut = get("cutOffAngle");
        auto cone = [&](float time, bool right) {
          float b = st.beamWidth, c = st.cutOffAngle;
          if (beam) valueAt(*beam, 1, false, time, right, &b);
          if (cut) valueAt(*cut, 1, false, time, right, &c);
          const float outer = std::clamp(c, 1e-4f, kMaxConeAngle);
          return std::make_pair(std::clamp(b, 0.0f, outer - 1e-5f), outer);
        };
        std::vector<const GltfAnimationChannel *> in;
        if (beam) in.push_back(beam);
        if (cut) in.push_back(cut);
        if (!in.empty()) {
          pointerChannel(channels,
                         sampler(resample(in, 1, false, false,
                                          [&](float time, bool right, float *out) {
                                            out[0] = cone(time, right).first;
                                          }),
                                 samplers),
                         at + "/spot/innerConeAngle");
          pointerChannel(channels,
                         sampler(resample(in, 1, false, false,
                                          [&](float time, bool right, float *out) {
                                            out[0] = cone(time, right).second;
                                          }),
                                 samplers),
                         at + "/spot/outerConeAngle");
          wrote = true;
        }
      }
    }
    return wrote;
  }

  if (const auto cams = camerasByNode_.find(&target);
      cams != camerasByNode_.end()) {
    if (const auto *ch = get("fieldOfView")) {
      const int s = sampler(resample({ch}, 1, false, false,
                                     [&](float time, bool right, float *out) {
                                       valueAt(*ch, 1, false, time, right, out);
                                       out[0] = perspectiveFov(out[0]);
                                     }),
                            samplers);
      for (int index : cams->second)
        pointerChannel(channels, s,
                       "/cameras/" + std::to_string(index) + "/perspective/yfov");
      wrote = true;
    }
  }
  return wrote;
}

void Writer::writeAnimations() {
  if (!animations_) return;
  const auto skipChannels = [&](const X3DNode *target, std::size_t count = 1) {
    report_.skippedAnimationChannels += count;
    if (target) report_.skippedChannelTargets.insert(report_.skippedChannelTargets.end(), count, target);
  };
  for (const GltfAnimation &animation : *animations_) {
    // Group the channels by target; within a target the last channel for
    // a field wins, like the last ROUTE event.
    std::vector<const X3DNode *> order;
    std::unordered_map<const X3DNode *, FieldChannels> byTarget;
    for (const GltfAnimationChannel &ch : animation.channels) {
      const bool rotation =
          ch.path == GltfAnimationChannel::Path::Rotation ||
          (ch.path == GltfAnimationChannel::Path::Property &&
           ch.field == "scaleOrientation");
      const auto morph = ch.path == GltfAnimationChannel::Path::Weights
                             ? morphs_.find(ch.target) : morphs_.end();
      const std::size_t width =
          ch.path == GltfAnimationChannel::Path::Weights
              ? (morph == morphs_.end() ? 0 : morph->second->targets.size())
          : rotation ? 4
          : ch.path != GltfAnimationChannel::Path::Property ? 3
          : (ch.field == "center" || ch.field.find("Color") != std::string::npos ||
             ch.field == "color")
              ? 3
              : 1;
      if (!ch.target || ch.times.empty() || width == 0 ||
          ch.values.size() != ch.times.size() * width ||
          !std::is_sorted(ch.times.begin(), ch.times.end())) {
        skipChannels(ch.target);
        continue;
      }
      auto [it, fresh] = byTarget.try_emplace(ch.target);
      if (fresh) order.push_back(ch.target);
      it->second[fieldKey(ch)] = &ch;
    }
    std::vector<std::string> samplers, channels;
    // Joint displacer weights, gathered per skin: glTF animates a mesh's
    // weights as one array.
    std::map<const hanim::SkinBinding *,
             std::vector<std::pair<std::size_t, const GltfAnimationChannel *>>>
        displacerWeights;
    for (const X3DNode *target : order) {
      const FieldChannels &f = byTarget[target];
      if (const auto d = skinDisplacers_.find(target); d != skinDisplacers_.end()) {
        for (const auto &[name, ch] : f) {
          if (name == "weight") displacerWeights[d->second.first].emplace_back(d->second.second, ch);
          else skipChannels(target);
        }
        continue;
      }
      FieldChannels nodeFields, pointerFields;
      for (const auto &[name, ch] : f) {
        const bool node = ch->path != GltfAnimationChannel::Path::Property ||
                          name == "center" || name == "scaleOrientation";
        (node ? nodeFields : pointerFields).emplace(name, ch);
      }
      if (const auto w = nodeFields.find("weights"); w != nodeFields.end()) {
        // Morph weights: every exported shape using the geometry.
        const auto nodes = morphNodes_.find(target);
        if (nodes == morphNodes_.end()) {
          skipChannels(target);
        } else {
          Keys keys;
          keys.times = w->second->times;
          keys.values = w->second->values;
          keys.width = 1;
          const int s = sampler(std::move(keys), samplers);
          for (int node : nodes->second) nodeChannel(channels, s, node, "weights");
        }
        nodeFields.erase(w);
      }
      const std::size_t before = channels.size();
      if (!nodeFields.empty())
        writeNodeChannels(*target, nodeFields, samplers, channels);
      if (channels.size() == before && !nodeFields.empty())
        skipChannels(target, nodeFields.size());
      if (!pointerFields.empty() &&
          !writePointerChannels(*target, pointerFields, samplers, channels))
        skipChannels(target, pointerFields.size());
    }
    for (const auto &bound_ : displacerWeights) { const auto &binding = std::get<0>(bound_); const auto &list = std::get<1>(bound_); // named, not bound: clang 14 cannot capture structured bindings
      const std::size_t n = binding->displacers.size();
      std::vector<float> rest;
      rest.reserve(n);
      for (const hanim::JointDisplacer &d : binding->displacers)
        rest.push_back(geombounds::getField<float>(*d.node, "weight", 0.0f));
      std::vector<const GltfAnimationChannel *> in;
      for (const auto &entry : list) in.push_back(entry.second);
      Keys keys = resample(in, n, false, false, [&](float time, bool right, float *out) {
        std::copy(rest.begin(), rest.end(), out);
        for (const auto &[k, ch] : list) valueAt(*ch, 1, false, time, right, &out[k]);
      });
      keys.width = 1; // glTF weights: one SCALAR per target per key
      const int s = sampler(std::move(keys), samplers);
      for (int node : skinMeshNodes_[binding->humanoid])
        nodeChannel(channels, s, node, "weights");
    }
    if (channels.empty()) continue;
    std::string json = "{";
    if (!animation.name.empty()) json += "\"name\":" + quote(animation.name) + ",";
    animationJson_.push_back(json + "\"channels\":[" + join(channels) +
                             "],\"samplers\":[" + join(samplers) + "]}");
  }
  report_.animations = animationJson_.size();
}

} // namespace x3d::runtime::extract::gltf_detail
