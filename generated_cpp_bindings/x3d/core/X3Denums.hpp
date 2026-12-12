#pragma once

// Auto-generated C++ 'enum class' definitions for the bounded X3D
// SimpleType enumerations (closed vocabularies) in the UOM spec.

#include <cstddef>
#include <string>

namespace x3d::core {

// AccessTypeChoices: accessTypeChoices are strictly allowed enumeration values for accessType, used when defining field declarations within a Script node or ProtoDeclare/ExternProtoDeclare statements. Original accessType name values in VRML97 were eventIn, eventOut, field, exposedField respectively. This list is bounded, no additional values are allowed.
enum class AccessTypeChoices {
    INITIALIZEONLY,  // "initializeOnly"
    INPUTONLY,  // "inputOnly"
    OUTPUTONLY,  // "outputOnly"
    INPUTOUTPUT,  // "inputOutput"
};

// AlphaModeChoices: Permitted values for Appearance alphaMode field. This list is bounded, no additional values are allowed.
enum class AlphaModeChoices {
    AUTO,  // "AUTO"
    OPAQUE,  // "OPAQUE"
    MASK,  // "MASK"
    BLEND,  // "BLEND"
};

// AppliedParametersChoices: Default global parameters for collision outputs of rigid body physics system. Contact node can override parent CollisionCollection node. Multiple optional values, but appliedParameters enumerations cannot be extended. This list is bounded, no additional values are allowed.
enum class AppliedParametersChoices {
    BOUNCE,  // ""BOUNCE""
    USER_FRICTION,  // ""USER_FRICTION""
    FRICTION_COEFFICIENT_2,  // ""FRICTION_COEFFICIENT_2""
    ERROR_REDUCTION,  // ""ERROR_REDUCTION""
    CONSTANT_FORCE,  // ""CONSTANT_FORCE""
    SPEED_1,  // ""SPEED_1""
    SPEED_2,  // ""SPEED_2""
    SLIP_1,  // ""SLIP_1""
    SLIP_2,  // ""SLIP_2""
};

// BiquadTypeFilterChoices: Permitted values for BiquadFilter type. X3D enumeration naming conventions are capitalized versions of Web Audio API enumerations, also changing hyphens to underscores. This list is bounded, no additional values are allowed.
enum class BiquadTypeFilterChoices {
    LOWPASS,  // "LOWPASS"
    HIGHPASS,  // "HIGHPASS"
    BANDPASS,  // "BANDPASS"
    LOWSHELF,  // "LOWSHELF"
    HIGHSHELF,  // "HIGHSHELF"
    PEAKING,  // "PEAKING"
    NOTCH,  // "NOTCH"
    ALLPASS,  // "ALLPASS"
};

// ChannelCountModeChoices: Permitted values for channelCountMode in X3DSoundChannelNode and X3DSoundDestinationNode. X3D enumeration naming conventions are capitalized versions of Web Audio API enumerations, also changing hyphens to underscores. This list is bounded, no additional values are allowed.
enum class ChannelCountModeChoices {
    MAX,  // "MAX"
    CLAMPED_MAX,  // "CLAMPED_MAX"
    EXPLICIT,  // "EXPLICIT"
};

// ChannelInterpretationChoices: Permitted values for channelInterpretation in X3DSoundChannelNode and X3DSoundDestinationNode. X3D enumeration naming conventions are capitalized versions of Web Audio API enumerations, also changing hyphens to underscores. This list is bounded, no additional values are allowed.
enum class ChannelInterpretationChoices {
    SPEAKERS,  // "SPEAKERS"
    DISCRETE,  // "DISCRETE"
};

// ClosureTypeChoices: closureTypeChoices are strictly allowed enumeration values for ArcClose2D closureType field. This list is bounded, no additional values are allowed.
enum class ClosureTypeChoices {
    PIE,  // "PIE"
    CHORD,  // "CHORD"
};

// ColorSpaceChoices: Permitted values for GaussianSplats colorSpace field, indicating color space of the reconstructed color values. This list is bounded, no additional values are allowed.
enum class ColorSpaceChoices {
    SRGB_REC709_DISPLAY,  // "SRGB_REC709_DISPLAY"
    LIN_REC709_DISPLAY,  // "LIN_REC709_DISPLAY"
};

// ComponentNameChoices: componentNameChoices are enumeration constants used to identify the profile for each scene-graph node, and also utilized by X3D element to identify the components required by the contained Scene. This list is bounded, no additional values are allowed.
enum class ComponentNameChoices {
    CORE,  // "Core"
    CADGEOMETRY,  // "CADGeometry"
    CUBEMAPTEXTURING,  // "CubeMapTexturing"
    DIS,  // "DIS"
    ENVIRONMENTALEFFECTS,  // "EnvironmentalEffects"
    ENVIRONMENTALSENSOR,  // "EnvironmentalSensor"
    EVENTUTILITIES,  // "EventUtilities"
    FOLLOWERS,  // "Followers"
    GAUSSIANSPLATS,  // "GaussianSplats"
    GEOMETRY2D,  // "Geometry2D"
    GEOMETRY3D,  // "Geometry3D"
    GEOSPATIAL,  // "Geospatial"
    GROUPING,  // "Grouping"
    HANIM,  // "HAnim"
    H_ANIM,  // "H-Anim"
    INTERPOLATION,  // "Interpolation"
    KEYDEVICESENSOR,  // "KeyDeviceSensor"
    LAYERING,  // "Layering"
    LAYOUT,  // "Layout"
    LIGHTING,  // "Lighting"
    NAVIGATION,  // "Navigation"
    NETWORKING,  // "Networking"
    NURBS,  // "NURBS"
    PARTICLESYSTEMS,  // "ParticleSystems"
    PICKING,  // "Picking"
    POINTINGDEVICESENSOR,  // "PointingDeviceSensor"
    TEXTUREPROJECTION,  // "TextureProjection"
    RENDERING,  // "Rendering"
    RIGIDBODYPHYSICS,  // "RigidBodyPhysics"
    SCRIPTING,  // "Scripting"
    SHADERS,  // "Shaders"
    SHAPE,  // "Shape"
    SOUND,  // "Sound"
    TEXT,  // "Text"
    TEXTURING,  // "Texturing"
    TEXTURING3D,  // "Texturing3D"
    TIME,  // "Time"
    VOLUMERENDERING,  // "VolumeRendering"
};

// DistanceModelChoices: Permitted values for SpatialSound distanceModel. X3D enumeration naming conventions are capitalized versions of Web Audio API enumerations, also changing hyphens to underscores. This list is bounded, no additional values are allowed.
enum class DistanceModelChoices {
    LINEAR,  // "LINEAR"
    INVERSE,  // "INVERSE"
    EXPONENTIAL,  // "EXPONENTIAL"
};

// FieldTypeChoices: fieldTypeChoices are enumerations for all allowed names of X3DField types. This list is bounded, no additional values are allowed.
enum class FieldTypeChoices {
    SFBOOL,  // "SFBool"
    MFBOOL,  // "MFBool"
    SFCOLOR,  // "SFColor"
    MFCOLOR,  // "MFColor"
    SFCOLORRGBA,  // "SFColorRGBA"
    MFCOLORRGBA,  // "MFColorRGBA"
    SFDOUBLE,  // "SFDouble"
    MFDOUBLE,  // "MFDouble"
    SFFLOAT,  // "SFFloat"
    MFFLOAT,  // "MFFloat"
    SFIMAGE,  // "SFImage"
    MFIMAGE,  // "MFImage"
    SFINT32,  // "SFInt32"
    MFINT32,  // "MFInt32"
    SFNODE,  // "SFNode"
    MFNODE,  // "MFNode"
    SFQUATERNION,  // "SFQuaternion"
    MFQUATERNION,  // "MFQuaternion"
    SFROTATION,  // "SFRotation"
    MFROTATION,  // "MFRotation"
    SFSTRING,  // "SFString"
    MFSTRING,  // "MFString"
    SFTIME,  // "SFTime"
    MFTIME,  // "MFTime"
    SFVEC2D,  // "SFVec2d"
    MFVEC2D,  // "MFVec2d"
    SFVEC2F,  // "SFVec2f"
    MFVEC2F,  // "MFVec2f"
    SFVEC3D,  // "SFVec3d"
    MFVEC3D,  // "MFVec3d"
    SFVEC3F,  // "SFVec3f"
    MFVEC3F,  // "MFVec3f"
    SFVEC4D,  // "SFVec4d"
    MFVEC4D,  // "MFVec4d"
    SFVEC4F,  // "SFVec4f"
    MFVEC4F,  // "MFVec4f"
    SFMATRIX3D,  // "SFMatrix3d"
    MFMATRIX3D,  // "MFMatrix3d"
    SFMATRIX3F,  // "SFMatrix3f"
    MFMATRIX3F,  // "MFMatrix3f"
    SFMATRIX4D,  // "SFMatrix4d"
    MFMATRIX4D,  // "MFMatrix4d"
    SFMATRIX4F,  // "SFMatrix4f"
    MFMATRIX4F,  // "MFMatrix4f"
};

// FogTypeChoices: fogTypeChoices are strictly allowed enumeration values for Fog node fogType field. This list is bounded, no additional values are allowed.
enum class FogTypeChoices {
    LINEAR,  // "LINEAR"
    EXPONENTIAL,  // "EXPONENTIAL"
};

// FontStyleChoices: fontStyleChoices are strictly allowed enumeration values for FontStyle/ScreenFontStyle node style field. This list is bounded, no additional values are allowed.
enum class FontStyleChoices {
    PLAIN,  // "PLAIN"
    BOLD,  // "BOLD"
    ITALIC,  // "ITALIC"
    BOLDITALIC,  // "BOLDITALIC"
};

// GeneratedCubeMapTextureUpdateChoices: generatedCubeMapTextureUpdateChoices are strictly allowed enumeration values for GeneratedCubeMapTexture field named 'update'. This list is bounded, no additional values are allowed.
enum class GeneratedCubeMapTextureUpdateChoices {
    NONE,  // "NONE"
    NEXT_FRAME_ONLY,  // "NEXT_FRAME_ONLY"
    ALWAYS,  // "ALWAYS"
};

// HanimVersionChoices: hanimVersionChoices enumeration constants are used to identify the allowed versions for an HAnimHumanoid node. Note that default HAnimHumanoid version is 2.0 for X3D version 4, and default is 1.0 for X3D version 3. This list is bounded, no additional values are allowed.
enum class HanimVersionChoices {
    _2_0,  // "2.0"
    _2_1,  // "2.1"
};

// JustifyChoices: justifyChoices are strictly allowed enumeration values for justify field in FontStyle and ScreenFontStyle nodes determining major and minor axis alignment (typically horizontal and vertical) of text layout. Note that intermediate commas and extraneous whitespace are disallowed by these strictly defined enumeration values. This list is bounded, no additional values are allowed.
enum class JustifyChoices {
    MIDDLE,  // ""MIDDLE""
    BEGIN,  // ""BEGIN""
    END,  // ""END""
    FIRST,  // ""FIRST""
};

// LayoutAlignChoices: Permitted combinations of horizontal and vertical values for the align field in the Layout node. Note that intermediate commas and extraneous whitespace are disallowed by these strictly defined enumeration values. This list is bounded, no additional values are allowed.
enum class LayoutAlignChoices {
    LEFT,  // ""LEFT""
    BOTTOM,  // ""BOTTOM""
    CENTER,  // ""CENTER""
    TOP,  // ""TOP""
    RIGHT,  // ""RIGHT""
};

// LayoutScaleModeChoices: Permitted combinations of horizontal and vertical values for the scaleMode field in the Layout node. Note that intermediate commas and extraneous whitespace are disallowed by these strictly defined enumeration values. This list is bounded, no additional values are allowed.
enum class LayoutScaleModeChoices {
    NONE,  // ""NONE""
    FRACTION,  // ""FRACTION""
    STRETCH,  // ""STRETCH""
    PIXEL,  // ""PIXEL""
};

// LayoutUnitsChoices: Permitted combinations of horizontal and vertical values for the offsetUnits field in the Layout node. Note that intermediate commas and extraneous whitespace are disallowed by these strictly defined enumeration values. This list is bounded, no additional values are allowed.
enum class LayoutUnitsChoices {
    WORLD,  // ""WORLD""
    FRACTION,  // ""FRACTION""
    PIXEL,  // ""PIXEL""
};

// MetaDirectionChoices: metaDirectionChoices are strictly allowed enumeration values for meta element direction field. This list is bounded, no additional values are allowed.
enum class MetaDirectionChoices {
    RTL,  // "rtl"
    LTR,  // "ltr"
};

// NetworkModeChoices: networkModeChoices are strictly allowed enumeration values for DIS field networkMode. This list is bounded, no additional values are allowed.
enum class NetworkModeChoices {
    STANDALONE,  // "standAlone"
    NETWORKREADER,  // "networkReader"
    NETWORKWRITER,  // "networkWriter"
};

// PeriodicWaveTypeChoices: Permitted values for PeriodicWave type. X3D enumeration naming conventions are capitalized versions of Web Audio API enumerations, also changing hyphens to underscores. This list is bounded, no additional values are allowed.
enum class PeriodicWaveTypeChoices {
    SINE,  // "SINE"
    SQUARE,  // "SQUARE"
    SAWTOOTH,  // "SAWTOOTH"
    TRIANGLE,  // "TRIANGLE"
    CUSTOM,  // "CUSTOM"
};

// PickSensorMatchCriterionChoices: pickSensorMatchCriterionChoices are strictly allowed enumeration values for X3DPickSensorNode node matchCriterion field. This list is bounded, no additional values are allowed.
enum class PickSensorMatchCriterionChoices {
    MATCH_ANY,  // "MATCH_ANY"
    MATCH_EVERY,  // "MATCH_EVERY"
    MATCH_ONLY_ONE,  // "MATCH_ONLY_ONE"
};

// ProfileNameChoices: profileNameChoices enumeration constants are used to identify the profile for each scene-graph node, and also utilized by X3D element to identify the profile of a contained Scene. Profiles correspond primarily to subsets of allowed X3D nodes. Some nodes in Interchange profile include fields that are ignored unless Immersive or Full profile is active. This list is bounded, no additional values are allowed.
enum class ProfileNameChoices {
    CORE,  // "Core"
    INTERCHANGE,  // "Interchange"
    CADINTERCHANGE,  // "CADInterchange"
    INTERACTIVE,  // "Interactive"
    IMMERSIVE,  // "Immersive"
    MEDICALINTERCHANGE,  // "MedicalInterchange"
    MPEG4INTERACTIVE,  // "MPEG4Interactive"
    FULL,  // "Full"
};

// ProjectionVolumeStyleTypeChoices: projectionVolumeStyleTypeChoices are strictly allowed enumeration values for ProjectionVolumeStyle field named 'type'. This list is bounded, no additional values are allowed.
enum class ProjectionVolumeStyleTypeChoices {
    MAX,  // "MAX"
    MIN,  // "MIN"
    AVERAGE,  // "AVERAGE"
};

// TextureBoundaryModeChoices: textureBoundaryModeChoices are strictly allowed enumeration values for TextureProperties boundaryMode* fields. This list is bounded, no additional values are allowed.
enum class TextureBoundaryModeChoices {
    CLAMP,  // "CLAMP"
    CLAMP_TO_EDGE,  // "CLAMP_TO_EDGE"
    CLAMP_TO_BOUNDARY,  // "CLAMP_TO_BOUNDARY"
    MIRRORED_REPEAT,  // "MIRRORED_REPEAT"
    REPEAT,  // "REPEAT"
};

// TextureCompressionModeChoices: textureCompressionModeChoices are strictly allowed enumeration values for TextureProperties field textureCompression. This list is bounded, no additional values are allowed.
enum class TextureCompressionModeChoices {
    DEFAULT,  // "DEFAULT"
    FASTEST,  // "FASTEST"
    HIGH,  // "HIGH"
    LOW,  // "LOW"
    MEDIUM,  // "MEDIUM"
    NICEST,  // "NICEST"
};

// TextureCoordinateGeneratorModeChoices: textureCoordinateGeneratorModeChoices are strictly allowed enumeration values for TextureCoordinateGenerator mode field. This list is bounded, no additional values are allowed.
enum class TextureCoordinateGeneratorModeChoices {
    SPHERE,  // "SPHERE"
    CAMERA_SPACE_NORMAL,  // "CAMERA_SPACE_NORMAL"
    CAMERA_SPACE_POSITION,  // "CAMERA_SPACE_POSITION"
    CAMERA_SPACE_REFLECTION_VECTOR,  // "CAMERA_SPACE_REFLECTION_VECTOR"
    SPHERE_LOCAL,  // "SPHERE_LOCAL"
    COORD,  // "COORD"
    COORD_EYE,  // "COORD_EYE"
    NOISE,  // "NOISE"
    NOISE_EYE,  // "NOISE_EYE"
    SPHERE_REFLECT,  // "SPHERE_REFLECT"
    SPHERE_REFLECT_LOCAL,  // "SPHERE_REFLECT_LOCAL"
};

// TextureMagnificationModeChoices: textureMagnificationModeChoices are strictly allowed enumeration values for TextureProperties field magnificationFilter. This list is bounded, no additional values are allowed.
enum class TextureMagnificationModeChoices {
    AVG_PIXEL,  // "AVG_PIXEL"
    DEFAULT,  // "DEFAULT"
    FASTEST,  // "FASTEST"
    NEAREST_PIXEL,  // "NEAREST_PIXEL"
    NICEST,  // "NICEST"
};

// TextureMinificationModeChoices: textureMinificationModeChoices are strictly allowed enumeration values for TextureProperties field minificationFilter. This list is bounded, no additional values are allowed.
enum class TextureMinificationModeChoices {
    AVG_PIXEL,  // "AVG_PIXEL"
    AVG_PIXEL_AVG_MIPMAP,  // "AVG_PIXEL_AVG_MIPMAP"
    AVG_PIXEL_NEAREST_MIPMAP,  // "AVG_PIXEL_NEAREST_MIPMAP"
    DEFAULT,  // "DEFAULT"
    FASTEST,  // "FASTEST"
    NEAREST_PIXEL,  // "NEAREST_PIXEL"
    NEAREST_PIXEL_AVG_MIPMAP,  // "NEAREST_PIXEL_AVG_MIPMAP"
    NEAREST_PIXEL_NEAREST_MIPMAP,  // "NEAREST_PIXEL_NEAREST_MIPMAP"
    NICEST,  // "NICEST"
};

// UnitCategoryChoices: unitCategoryChoices are strictly allowed enumeration values for standard units in the UNIT statement. This list is bounded, no additional values are allowed.
enum class UnitCategoryChoices {
    ANGLE,  // "angle"
    FORCE,  // "force"
    LENGTH,  // "length"
    MASS,  // "mass"
};

// WaveShaperOversampleChoices: Permitted values for WaveShaper oversample field. This list is bounded, no additional values are allowed.
enum class WaveShaperOversampleChoices {
    NONE,  // "NONE"
    _2X,  // "2X"
    _4X,  // "4X"
};

// X3dVersionChoices: x3dVersionChoices enumeration string constants are used to identify the allowed versions for an X3D scene graph. This list is bounded, no additional values are allowed.
enum class X3dVersionChoices {
    _3_0,  // "3.0"
    _3_1,  // "3.1"
    _3_2,  // "3.2"
    _3_3,  // "3.3"
    _4_0,  // "4.0"
    _4_1,  // "4.1"
};

// X3D-token <-> enum-value conversions for the bounded enums above.
std::string to_string(AccessTypeChoices value);
bool from_string(const std::string& token, AccessTypeChoices& out);

std::string to_string(AlphaModeChoices value);
bool from_string(const std::string& token, AlphaModeChoices& out);

std::string to_string(AppliedParametersChoices value);
bool from_string(const std::string& token, AppliedParametersChoices& out);

std::string to_string(BiquadTypeFilterChoices value);
bool from_string(const std::string& token, BiquadTypeFilterChoices& out);

std::string to_string(ChannelCountModeChoices value);
bool from_string(const std::string& token, ChannelCountModeChoices& out);

inline std::string to_string(ChannelInterpretationChoices value) {
    switch (value) {
    case ChannelInterpretationChoices::SPEAKERS: return "SPEAKERS";
    case ChannelInterpretationChoices::DISCRETE: return "DISCRETE";
    }
    return "";
}

inline bool from_string(const std::string& token, ChannelInterpretationChoices& out) {
    if (token == "SPEAKERS") { out = ChannelInterpretationChoices::SPEAKERS; return true; }
    if (token == "DISCRETE") { out = ChannelInterpretationChoices::DISCRETE; return true; }
    return false;
}

inline std::string to_string(ClosureTypeChoices value) {
    switch (value) {
    case ClosureTypeChoices::PIE: return "PIE";
    case ClosureTypeChoices::CHORD: return "CHORD";
    }
    return "";
}

inline bool from_string(const std::string& token, ClosureTypeChoices& out) {
    if (token == "PIE") { out = ClosureTypeChoices::PIE; return true; }
    if (token == "CHORD") { out = ClosureTypeChoices::CHORD; return true; }
    return false;
}

inline std::string to_string(ColorSpaceChoices value) {
    switch (value) {
    case ColorSpaceChoices::SRGB_REC709_DISPLAY: return "SRGB_REC709_DISPLAY";
    case ColorSpaceChoices::LIN_REC709_DISPLAY: return "LIN_REC709_DISPLAY";
    }
    return "";
}

inline bool from_string(const std::string& token, ColorSpaceChoices& out) {
    if (token == "SRGB_REC709_DISPLAY") { out = ColorSpaceChoices::SRGB_REC709_DISPLAY; return true; }
    if (token == "LIN_REC709_DISPLAY") { out = ColorSpaceChoices::LIN_REC709_DISPLAY; return true; }
    return false;
}

std::string to_string(ComponentNameChoices value);
bool from_string(const std::string& token, ComponentNameChoices& out);

std::string to_string(DistanceModelChoices value);
bool from_string(const std::string& token, DistanceModelChoices& out);

std::string to_string(FieldTypeChoices value);
bool from_string(const std::string& token, FieldTypeChoices& out);

inline std::string to_string(FogTypeChoices value) {
    switch (value) {
    case FogTypeChoices::LINEAR: return "LINEAR";
    case FogTypeChoices::EXPONENTIAL: return "EXPONENTIAL";
    }
    return "";
}

inline bool from_string(const std::string& token, FogTypeChoices& out) {
    if (token == "LINEAR") { out = FogTypeChoices::LINEAR; return true; }
    if (token == "EXPONENTIAL") { out = FogTypeChoices::EXPONENTIAL; return true; }
    return false;
}

std::string to_string(FontStyleChoices value);
bool from_string(const std::string& token, FontStyleChoices& out);

std::string to_string(GeneratedCubeMapTextureUpdateChoices value);
bool from_string(const std::string& token, GeneratedCubeMapTextureUpdateChoices& out);

inline std::string to_string(HanimVersionChoices value) {
    switch (value) {
    case HanimVersionChoices::_2_0: return "2.0";
    case HanimVersionChoices::_2_1: return "2.1";
    }
    return "";
}

inline bool from_string(const std::string& token, HanimVersionChoices& out) {
    if (token == "2.0") { out = HanimVersionChoices::_2_0; return true; }
    if (token == "2.1") { out = HanimVersionChoices::_2_1; return true; }
    return false;
}

std::string to_string(JustifyChoices value);
bool from_string(const std::string& token, JustifyChoices& out);

std::string to_string(LayoutAlignChoices value);
bool from_string(const std::string& token, LayoutAlignChoices& out);

std::string to_string(LayoutScaleModeChoices value);
bool from_string(const std::string& token, LayoutScaleModeChoices& out);

std::string to_string(LayoutUnitsChoices value);
bool from_string(const std::string& token, LayoutUnitsChoices& out);

inline std::string to_string(MetaDirectionChoices value) {
    switch (value) {
    case MetaDirectionChoices::RTL: return "rtl";
    case MetaDirectionChoices::LTR: return "ltr";
    }
    return "";
}

inline bool from_string(const std::string& token, MetaDirectionChoices& out) {
    if (token == "rtl") { out = MetaDirectionChoices::RTL; return true; }
    if (token == "ltr") { out = MetaDirectionChoices::LTR; return true; }
    return false;
}

std::string to_string(NetworkModeChoices value);
bool from_string(const std::string& token, NetworkModeChoices& out);

std::string to_string(PeriodicWaveTypeChoices value);
bool from_string(const std::string& token, PeriodicWaveTypeChoices& out);

std::string to_string(PickSensorMatchCriterionChoices value);
bool from_string(const std::string& token, PickSensorMatchCriterionChoices& out);

std::string to_string(ProfileNameChoices value);
bool from_string(const std::string& token, ProfileNameChoices& out);

std::string to_string(ProjectionVolumeStyleTypeChoices value);
bool from_string(const std::string& token, ProjectionVolumeStyleTypeChoices& out);

std::string to_string(TextureBoundaryModeChoices value);
bool from_string(const std::string& token, TextureBoundaryModeChoices& out);

std::string to_string(TextureCompressionModeChoices value);
bool from_string(const std::string& token, TextureCompressionModeChoices& out);

std::string to_string(TextureCoordinateGeneratorModeChoices value);
bool from_string(const std::string& token, TextureCoordinateGeneratorModeChoices& out);

std::string to_string(TextureMagnificationModeChoices value);
bool from_string(const std::string& token, TextureMagnificationModeChoices& out);

std::string to_string(TextureMinificationModeChoices value);
bool from_string(const std::string& token, TextureMinificationModeChoices& out);

std::string to_string(UnitCategoryChoices value);
bool from_string(const std::string& token, UnitCategoryChoices& out);

std::string to_string(WaveShaperOversampleChoices value);
bool from_string(const std::string& token, WaveShaperOversampleChoices& out);

std::string to_string(X3dVersionChoices value);
bool from_string(const std::string& token, X3dVersionChoices& out);

// The X3D tokens of each bounded enum, in specification order.
template <class E> struct EnumTokens;
template <> struct EnumTokens<AccessTypeChoices> {
    static constexpr const char *values[] = {"initializeOnly", "inputOnly", "outputOnly", "inputOutput"};
};
template <> struct EnumTokens<AlphaModeChoices> {
    static constexpr const char *values[] = {"AUTO", "OPAQUE", "MASK", "BLEND"};
};
template <> struct EnumTokens<AppliedParametersChoices> {
    static constexpr const char *values[] = {"BOUNCE", "USER_FRICTION", "FRICTION_COEFFICIENT_2", "ERROR_REDUCTION", "CONSTANT_FORCE", "SPEED_1", "SPEED_2", "SLIP_1", "SLIP_2"};
};
template <> struct EnumTokens<BiquadTypeFilterChoices> {
    static constexpr const char *values[] = {"LOWPASS", "HIGHPASS", "BANDPASS", "LOWSHELF", "HIGHSHELF", "PEAKING", "NOTCH", "ALLPASS"};
};
template <> struct EnumTokens<ChannelCountModeChoices> {
    static constexpr const char *values[] = {"MAX", "CLAMPED_MAX", "EXPLICIT"};
};
template <> struct EnumTokens<ChannelInterpretationChoices> {
    static constexpr const char *values[] = {"SPEAKERS", "DISCRETE"};
};
template <> struct EnumTokens<ClosureTypeChoices> {
    static constexpr const char *values[] = {"PIE", "CHORD"};
};
template <> struct EnumTokens<ColorSpaceChoices> {
    static constexpr const char *values[] = {"SRGB_REC709_DISPLAY", "LIN_REC709_DISPLAY"};
};
template <> struct EnumTokens<ComponentNameChoices> {
    static constexpr const char *values[] = {"Core", "CADGeometry", "CubeMapTexturing", "DIS", "EnvironmentalEffects", "EnvironmentalSensor", "EventUtilities", "Followers", "GaussianSplats", "Geometry2D", "Geometry3D", "Geospatial", "Grouping", "HAnim", "H-Anim", "Interpolation", "KeyDeviceSensor", "Layering", "Layout", "Lighting", "Navigation", "Networking", "NURBS", "ParticleSystems", "Picking", "PointingDeviceSensor", "TextureProjection", "Rendering", "RigidBodyPhysics", "Scripting", "Shaders", "Shape", "Sound", "Text", "Texturing", "Texturing3D", "Time", "VolumeRendering"};
};
template <> struct EnumTokens<DistanceModelChoices> {
    static constexpr const char *values[] = {"LINEAR", "INVERSE", "EXPONENTIAL"};
};
template <> struct EnumTokens<FieldTypeChoices> {
    static constexpr const char *values[] = {"SFBool", "MFBool", "SFColor", "MFColor", "SFColorRGBA", "MFColorRGBA", "SFDouble", "MFDouble", "SFFloat", "MFFloat", "SFImage", "MFImage", "SFInt32", "MFInt32", "SFNode", "MFNode", "SFQuaternion", "MFQuaternion", "SFRotation", "MFRotation", "SFString", "MFString", "SFTime", "MFTime", "SFVec2d", "MFVec2d", "SFVec2f", "MFVec2f", "SFVec3d", "MFVec3d", "SFVec3f", "MFVec3f", "SFVec4d", "MFVec4d", "SFVec4f", "MFVec4f", "SFMatrix3d", "MFMatrix3d", "SFMatrix3f", "MFMatrix3f", "SFMatrix4d", "MFMatrix4d", "SFMatrix4f", "MFMatrix4f"};
};
template <> struct EnumTokens<FogTypeChoices> {
    static constexpr const char *values[] = {"LINEAR", "EXPONENTIAL"};
};
template <> struct EnumTokens<FontStyleChoices> {
    static constexpr const char *values[] = {"PLAIN", "BOLD", "ITALIC", "BOLDITALIC"};
};
template <> struct EnumTokens<GeneratedCubeMapTextureUpdateChoices> {
    static constexpr const char *values[] = {"NONE", "NEXT_FRAME_ONLY", "ALWAYS"};
};
template <> struct EnumTokens<HanimVersionChoices> {
    static constexpr const char *values[] = {"2.0", "2.1"};
};
template <> struct EnumTokens<JustifyChoices> {
    static constexpr const char *values[] = {"MIDDLE", "BEGIN", "END", "FIRST"};
};
template <> struct EnumTokens<LayoutAlignChoices> {
    static constexpr const char *values[] = {"LEFT", "BOTTOM", "CENTER", "TOP", "RIGHT"};
};
template <> struct EnumTokens<LayoutScaleModeChoices> {
    static constexpr const char *values[] = {"NONE", "FRACTION", "STRETCH", "PIXEL"};
};
template <> struct EnumTokens<LayoutUnitsChoices> {
    static constexpr const char *values[] = {"WORLD", "FRACTION", "PIXEL"};
};
template <> struct EnumTokens<MetaDirectionChoices> {
    static constexpr const char *values[] = {"rtl", "ltr"};
};
template <> struct EnumTokens<NetworkModeChoices> {
    static constexpr const char *values[] = {"standAlone", "networkReader", "networkWriter"};
};
template <> struct EnumTokens<PeriodicWaveTypeChoices> {
    static constexpr const char *values[] = {"SINE", "SQUARE", "SAWTOOTH", "TRIANGLE", "CUSTOM"};
};
template <> struct EnumTokens<PickSensorMatchCriterionChoices> {
    static constexpr const char *values[] = {"MATCH_ANY", "MATCH_EVERY", "MATCH_ONLY_ONE"};
};
template <> struct EnumTokens<ProfileNameChoices> {
    static constexpr const char *values[] = {"Core", "Interchange", "CADInterchange", "Interactive", "Immersive", "MedicalInterchange", "MPEG4Interactive", "Full"};
};
template <> struct EnumTokens<ProjectionVolumeStyleTypeChoices> {
    static constexpr const char *values[] = {"MAX", "MIN", "AVERAGE"};
};
template <> struct EnumTokens<TextureBoundaryModeChoices> {
    static constexpr const char *values[] = {"CLAMP", "CLAMP_TO_EDGE", "CLAMP_TO_BOUNDARY", "MIRRORED_REPEAT", "REPEAT"};
};
template <> struct EnumTokens<TextureCompressionModeChoices> {
    static constexpr const char *values[] = {"DEFAULT", "FASTEST", "HIGH", "LOW", "MEDIUM", "NICEST"};
};
template <> struct EnumTokens<TextureCoordinateGeneratorModeChoices> {
    static constexpr const char *values[] = {"SPHERE", "CAMERA_SPACE_NORMAL", "CAMERA_SPACE_POSITION", "CAMERA_SPACE_REFLECTION_VECTOR", "SPHERE_LOCAL", "COORD", "COORD_EYE", "NOISE", "NOISE_EYE", "SPHERE_REFLECT", "SPHERE_REFLECT_LOCAL"};
};
template <> struct EnumTokens<TextureMagnificationModeChoices> {
    static constexpr const char *values[] = {"AVG_PIXEL", "DEFAULT", "FASTEST", "NEAREST_PIXEL", "NICEST"};
};
template <> struct EnumTokens<TextureMinificationModeChoices> {
    static constexpr const char *values[] = {"AVG_PIXEL", "AVG_PIXEL_AVG_MIPMAP", "AVG_PIXEL_NEAREST_MIPMAP", "DEFAULT", "FASTEST", "NEAREST_PIXEL", "NEAREST_PIXEL_AVG_MIPMAP", "NEAREST_PIXEL_NEAREST_MIPMAP", "NICEST"};
};
template <> struct EnumTokens<UnitCategoryChoices> {
    static constexpr const char *values[] = {"angle", "force", "length", "mass"};
};
template <> struct EnumTokens<WaveShaperOversampleChoices> {
    static constexpr const char *values[] = {"NONE", "2X", "4X"};
};
template <> struct EnumTokens<X3dVersionChoices> {
    static constexpr const char *values[] = {"3.0", "3.1", "3.2", "3.3", "4.0", "4.1"};
};

// Tokens an earlier X3D version spells differently (X3D 4.1 replaced
// hyphens and run-together words with underscores). from_string accepts
// both spellings. Each row is: current spelling, earlier spelling, and the
// last version that used the earlier one.
struct EnumRespelling {
    const char* current;
    const char* legacy;
    int lastMajor;
    int lastMinor;
};
inline constexpr EnumRespelling kEnumRespellings[] = {
    {"FRICTION_COEFFICIENT_2", "FRICTION_COEFFICIENT-2", 4, 0},
    {"SPEED_1", "SPEED-1", 4, 0},
    {"SPEED_2", "SPEED-2", 4, 0},
    {"SLIP_1", "SLIP-1", 4, 0},
    {"SLIP_2", "SLIP-2", 4, 0},
    {"CAMERA_SPACE_NORMAL", "CAMERASPACENORMAL", 4, 0},
    {"CAMERA_SPACE_POSITION", "CAMERASPACEPOSITION", 4, 0},
    {"CAMERA_SPACE_REFLECTION_VECTOR", "CAMERASPACEREFLECTIONVECTOR", 4, 0},
    {"SPHERE_LOCAL", "SPHERE-LOCAL", 4, 0},
    {"COORD_EYE", "COORD-EYE", 4, 0},
    {"NOISE_EYE", "NOISE-EYE", 4, 0},
    {"SPHERE_REFLECT", "SPHERE-REFLECT", 4, 0},
    {"SPHERE_REFLECT_LOCAL", "SPHERE-REFLECT-LOCAL", 4, 0},
};

namespace enum_detail {
template <class F>
inline std::string mapTokens(const std::string& tokens, F&& one) {
    std::string out;
    std::size_t i = 0;
    while (i < tokens.size()) {
        const std::size_t j = tokens.find(' ', i);
        const std::size_t end = j == std::string::npos ? tokens.size() : j;
        out += one(tokens.substr(i, end - i));
        if (j == std::string::npos) break;
        out += ' ';
        i = j + 1;
    }
    return out;
}
} // namespace enum_detail

/// The spelling a document declaring X3D major.minor uses for each token.
inline std::string enumTokensForVersion(const std::string& tokens, int major,
                                        int minor) {
    return enum_detail::mapTokens(tokens, [&](const std::string& t) {
        for (const auto& r : kEnumRespellings)
            if (t == r.current && (major < r.lastMajor ||
                                   (major == r.lastMajor && minor <= r.lastMinor)))
                return std::string(r.legacy);
        return t;
    });
}

/// Each token in its current spelling.
inline std::string canonicalEnumTokens(const std::string& tokens) {
    return enum_detail::mapTokens(tokens, [](const std::string& t) {
        for (const auto& r : kEnumRespellings)
            if (t == r.legacy) return std::string(r.current);
        return t;
    });
}

} // namespace x3d::core
