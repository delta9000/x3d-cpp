#include "NativeMemory.hpp"

#include "CoreTypes.hpp"

#include <stdexcept>

namespace x3d::runtime {
namespace {

template <class Vec> bool sized(const std::any &value, std::size_t &bytes) {
  const auto *list = std::any_cast<Vec>(&value);
  if (!list) return false;
  bytes = list->size() * sizeof(typename Vec::value_type);
  return true;
}

// Several MF types may share one C++ type, which this does not mind.
template <class... Vecs> std::size_t firstSized(const std::any &value) {
  std::size_t bytes = 0;
  (void)(sized<Vecs>(value, bytes) || ...);
  return bytes;
}

} // namespace

std::size_t NativeMemory::bytesOf(const std::any &value) {
  if (const auto *text = std::any_cast<SFString>(&value)) return text->size();
  if (const auto *image = std::any_cast<SFImage>(&value)) return image->data.size();
  if (const auto *list = std::any_cast<MFString>(&value)) {
    std::size_t bytes = list->size() * sizeof(SFString);
    for (const auto &text : *list) bytes += text.size();
    return bytes;
  }
  if (const auto *list = std::any_cast<MFImage>(&value)) {
    std::size_t bytes = list->size() * sizeof(SFImage);
    for (const auto &image : *list) bytes += image.data.size();
    return bytes;
  }
  return firstSized<MFFloat, MFInt32, MFVec3f, MFVec2f, MFNode, MFRotation, MFColor, MFColorRGBA, MFBool,
                    MFDouble, MFTime, MFVec4f, MFVec2d, MFVec3d, MFVec4d, MFQuaternion, MFMatrix3f, MFMatrix4f,
                    MFMatrix3d, MFMatrix4d>(value);
}

bool NativeMemory::fits(std::size_t growth) {
  const auto room = [&] { return used_ <= limit_ && growth <= limit_ - used_; };
  if (room()) return true;
  // Nodes the scene dropped still hold their charge.
  std::erase_if(fields_, [&](const auto &entry) {
    const Held &held = entry.second;
    if (!held.owned || !held.owner.expired()) return false;
    used_ -= held.bytes;
    return true;
  });
  return room();
}

void NativeMemory::chargeField(X3DNode *node, const std::shared_ptr<X3DNode> &owner, const std::string &field,
                               std::size_t bytes) {
  const bool small = bytes <= kSmallValue;
  if (small && fields_.empty()) return;
  FieldAddress key{node, field};
  auto held = fields_.find(key);
  std::size_t before = held == fields_.end() ? 0 : held->second.bytes;
  if (small) {
    if (held == fields_.end()) return;
    used_ -= before;
    fields_.erase(held);
    return;
  }
  if (bytes > before && !fits(bytes - before)) {
    throw std::length_error("the scene's Scripts may hold at most " + std::to_string(limit_) +
                            " bytes of field values, nodes and names");
  }
  // fits() may have dropped the entry of an earlier node at this address.
  Held &entry = fields_[std::move(key)];
  used_ = used_ - entry.bytes + bytes;
  entry = {bytes, owner, owner != nullptr};
}

void NativeMemory::releaseEntry(const std::string &key) {
  const auto held = fields_.find(FieldAddress{nullptr, key});
  if (held == fields_.end()) return;
  used_ -= held->second.bytes;
  fields_.erase(held);
}

void NativeMemory::charge(std::size_t bytes) {
  if (!fits(bytes))
    throw std::length_error("the scene's Scripts may hold at most " + std::to_string(limit_) +
                            " bytes of field values, nodes and names");
  used_ += bytes;
}

} // namespace x3d::runtime
