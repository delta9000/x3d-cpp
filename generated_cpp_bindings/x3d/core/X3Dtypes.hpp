#pragma once

#include <atomic>
#include <compare>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace x3d::nodes { class X3DNode; }

namespace x3d::core {

using nodes::X3DNode;

// Node declarations need only references to the reflection records.
struct FieldInfo;
class NodeVisitor;
struct RangeDiagnostic;
using FieldTable = std::vector<FieldInfo>;

/**
 * @brief An X3D specification version, e.g. {4, 1}.
 * @details The bindings are generated from the newest UOM, so they hold
 *          every node and field of every version up to it. Each node
 *          type and field carries the earliest version that defines it
 *          (X3DNode::introducedIn(), FieldInfo::since) so readers and
 *          validators can tell when a document needs a newer version
 *          than it declares (ADR-0077).
 */
struct X3DVersion {
    int major = 3;
    int minor = 0;
    friend constexpr auto operator<=>(const X3DVersion&,
                                      const X3DVersion&) = default;
    std::string str() const;
};

/**
 * @brief The stored value of a node field that can be large.
 * @details Copies share one allocation until one of them is written
 *          (ADR-0132). Null reads as an empty value. Concurrent use of
 *          two copies is safe; one copy needs the caller's own locking.
 */
template <class T> class SharedField {
public:
    SharedField() noexcept = default;
    SharedField(T value) : value_(std::make_shared<T>(std::move(value))) {}

    const T& get() const {
        static const T empty{};
        return value_ ? *value_ : empty;
    }
    SharedField& operator=(const T& value) { return write(value); }
    SharedField& operator=(T&& value) { return write(std::move(value)); }

private:
    template <class V> SharedField& write(V&& value) {
        if (writable()) *value_ = std::forward<V>(value);
        else value_ = std::make_shared<T>(std::forward<V>(value));
        return *this;
    }
    // Writing in place keeps the capacity of a field that changes every tick.
    bool writable() const {
#if defined(X3D_CPP_MOVE_WRITTEN_FIELDS)
        return false; // Sanitizer builds: catch a borrowed value read after a write.
#else
        if (value_.use_count() != 1) return false;
        // Pair with the release of the last other owner, maybe on another thread.
        std::atomic_thread_fence(std::memory_order_acquire);
        return true;
#endif
    }

    std::shared_ptr<T> value_;
};

// Special structs. Equality is exact member-wise comparison (C++20
// defaulted operator==, which also synthesizes !=). Vocabulary, not
// math: no epsilon, no arithmetic (ADR-0012).

    struct SFVec2d {
        double x, y;
        bool operator==(const SFVec2d&) const = default;
    };

    struct SFVec2f {
        float x, y;
        bool operator==(const SFVec2f&) const = default;
    };

    struct SFVec3d {
        double x, y, z;
        bool operator==(const SFVec3d&) const = default;
    };

    struct SFVec3f {
        float x, y, z;
        bool operator==(const SFVec3f&) const = default;
    };

    struct SFVec4d {
        double x, y, z, w;
        bool operator==(const SFVec4d&) const = default;
    };

    struct SFVec4f {
        float x, y, z, w;
        bool operator==(const SFVec4f&) const = default;
    };

    // X3D 4.1: a double-precision quaternion, components in x y z w order
    // (the UOM's tupleSize 4; default 0 0 0 0).
    struct SFQuaternion {
        double x, y, z, w;
        bool operator==(const SFQuaternion&) const = default;
    };

    struct SFColor {
        float r, g, b;
        bool operator==(const SFColor&) const = default;
    };

    struct SFColorRGBA {
        float r, g, b, a;
        bool operator==(const SFColorRGBA&) const = default;
    };

    struct SFRotation {
        float x, y, z, angle;
        bool operator==(const SFRotation&) const = default;
    };

    struct SFMatrix3d {
        double matrix[3][3];
        bool operator==(const SFMatrix3d&) const = default;
    };

    struct SFMatrix3f {
        float matrix[3][3];
        bool operator==(const SFMatrix3f&) const = default;
    };

    struct SFMatrix4d {
        double matrix[4][4];
        bool operator==(const SFMatrix4d&) const = default;
    };

    struct SFMatrix4f {
        float matrix[4][4];
        bool operator==(const SFMatrix4f&) const = default;
    };

    struct SFImage {
        int width, height, numComponents;
        std::vector<unsigned char> data;
        bool operator==(const SFImage&) const = default;
    };

typedef bool SFBool;
typedef double SFDouble;
typedef float SFFloat;
typedef int SFInt32;
using SFNode = std::shared_ptr<nodes::X3DNode>;
typedef std::string SFString;
typedef double SFTime;
typedef std::vector<bool> MFBool;
typedef std::vector<SFColor> MFColor;
typedef std::vector<SFColorRGBA> MFColorRGBA;
typedef std::vector<double> MFDouble;
typedef std::vector<float> MFFloat;
typedef std::vector<SFImage> MFImage;
typedef std::vector<int> MFInt32;
typedef std::vector<SFMatrix3d> MFMatrix3d;
typedef std::vector<SFMatrix3f> MFMatrix3f;
typedef std::vector<SFMatrix4d> MFMatrix4d;
typedef std::vector<SFMatrix4f> MFMatrix4f;
using MFNode = std::vector<std::shared_ptr<nodes::X3DNode>>;
typedef std::vector<SFQuaternion> MFQuaternion;
typedef std::vector<SFRotation> MFRotation;
typedef std::vector<std::string> MFString;
typedef std::vector<double> MFTime;
typedef std::vector<SFVec2d> MFVec2d;
typedef std::vector<SFVec2f> MFVec2f;
typedef std::vector<SFVec3d> MFVec3d;
typedef std::vector<SFVec3f> MFVec3f;
typedef std::vector<SFVec4d> MFVec4d;
typedef std::vector<SFVec4f> MFVec4f;
typedef std::string xs_nmtoken;


} // namespace x3d::core
