"""Cited, version-keyed corrections for known errata in the ISO UOM source.

The UOM is a Web3D-generated artifact and occasionally carries data bugs (a field's
accessType wrong in one revision, fixed in the next). Hand-patching the extracted
manifest would break the moat contract that the committed criteria JSON is
byte-faithful to the UOM (its `uomManifestHash` derives from the pure extraction).

Instead, errata are an OVERLAY applied at load time (`version_resolve.load_manifest`),
never written back to disk. Each erratum is GUARDED: it only fires when the field's
current value matches `from` (and the type guard, if any), so it is *self-disabling*
— the day Web3D fixes the source UOM and we re-extract, the guard misses and the
overlay becomes a no-op. Every erratum carries evidence + the revision that corrected
it, so the applied set is itself a citable conformance artifact.

To add an erratum: append a record below with full provenance. Keep them rare and
evidence-backed — this is a correction list for *proven* source bugs, not a place to
encode opinions about the spec.
"""
from __future__ import annotations

from typing import Any, Dict, List

# Each record: which version's manifest, which (node, field, attr) to correct, the
# guarded `from`→`to` change, an optional `type` guard, and full provenance.
ERRATA: List[Dict[str, Any]] = [
    *(
        {
            "version": version,
            "nodes": ["TextureProperties"],
            "field": field,
            "type": "SFString",
            "attr": "default",
            "from": "FASTEST",
            "to": "DEFAULT",
            "reason": "The UOM gives FASTEST where the field table gives DEFAULT.",
            "corrected_in": "unresolved (vendored UOM)",
            "evidence": (
                f"ISO/IEC 19775-1:2023 §18.4.9 TextureProperties field table: "
                f'`SFString [in,out] {field} "DEFAULT"`.'
            ),
        }
        for version in ("4.0", "4.1")
        for field in ("magnificationFilter", "minificationFilter", "textureCompression")
    ),
    *(
        {
            "version": version,
            "nodes": ["SpotLight"],
            "field": field,
            "type": "SFFloat",
            "attr": "maxInclusive",
            "from": "1.570796",
            "to": "1.5707963267948966",
            "reason": "The truncated UOM value is below the float32 representation of pi/2.",
            "corrected_in": "unresolved (vendored UOM)",
            "evidence": "The X3D 4.0 and 4.1 SpotLight clauses specify an inclusive maximum of pi/2.",
        }
        for version in ("4.0", "4.1")
        for field in ("beamWidth", "cutOffAngle")
    ),
    *(
        {
            "version": "4.0",
            "nodes": ["DynamicsCompressor"],
            "field": "reduction",
            "type": "SFFloat",
            "attr": attribute,
            "from": old,
            "to": new,
            "reason": "Part 1 reports gain reduction as a nonnegative attenuation amount.",
            "corrected_in": "unresolved (vendored UOM)",
            "evidence": (
                "ISO/IEC 19775-1:2023 §16.4.11 specifies [0,∞) for reduction. "
                "The X3D 4.0 UOM instead specifies maxInclusive=0."
            ),
        }
        for attribute, old, new in (("minInclusive", None, "0"), ("maxInclusive", "0", None))
    ),
    *(
        {
            "version": version,
            "nodes": ["Appearance"],
            "field": "backMaterial",
            "attr": "acceptableNodeTypes",
            "from": ["X3DMaterialNode"],
            "to": ["X3DOneSidedMaterialNode"],
            "type": "SFNode",
            "reason": "Only one-sided material nodes are permitted on the back face.",
            "corrected_in": "unresolved (vendored UOM)",
            "evidence": (
                f"ISO/IEC 19775-1 X3D {version} §12.4.2 Appearance declares "
                "backMaterial as X3DOneSidedMaterialNode, while the vendored "
                "UOM lists X3DMaterialNode."
            ),
        }
        for version in ("4.0", "4.1")
    ),
    {
        "version": "3.0",
        "nodes": ["Viewpoint", "GeoViewpoint"],  # both flatten X3DViewpointNode.orientation
        "field": "orientation",
        "attr": "accessType",
        "from": "initializeOnly",
        "to": "inputOutput",
        "type": "SFRotation",  # distinguishes from Extrusion.orientation (inputOnly MFRotation)
        "reason": (
            "X3D 3.0 UOM erratum: X3DViewpointNode.orientation declared "
            "initializeOnly but is inputOutput — the field is routable "
            "(animated viewpoints) and carries set_orientation/orientation_changed "
            "event aliases."
        ),
        "corrected_in": "3.1",
        "evidence": (
            "X3dUnifiedObjectModel-3.0.xml Viewpoint.orientation accessType="
            "initializeOnly vs 3.1 inputOutput; set_orientation + orientation_changed "
            "present as field-name enumerations in the same 3.0 UOM; 11 official "
            "3.0 corpus files route through it."
        ),
    },
    {
        "version": "4.1",
        "nodes": ["MovieTexture"],
        "field": "hasSound",
        "attr": "type",
        "from": "SFInt32",
        "to": "SFBool",
        "reason": (
            "X3D 4.1 UOM erratum: MovieTexture.hasSound is declared SFInt32, but it "
            "is a yes/no output: the draft standard declares `SFBool [out] hasSound` "
            "and says it \"indicates whether the movie file includes one or more "
            "audio tracks\"."
        ),
        "corrected_in": "unresolved (UOM 2026-11-08)",
        "evidence": (
            "X3dUnifiedObjectModel-4.1.xml (2026-05-10 and 2026-11-08) MovieTexture hasSound "
            "type=SFInt32 vs ISO/IEC 19775-1 v4.1 CD §18.4.2 MovieTexture field "
            "table `SFBool [out] hasSound` and Mantis 1534 (x3d-public, 2026-05-03)."
        ),
    },
    {
        "version": "4.1",
        "nodes": ["HAnimPose"],
        "field": "set_fraction",
        "attr": "type",
        "from": "SFTime",
        "to": "SFFloat",
        "reason": (
            "X3D 4.1 UOM erratum: HAnimPose.set_fraction is declared SFTime, but it "
            "is a fraction in [0,1] (the UOM's own description) and the draft "
            "standard declares `SFFloat [in] set_fraction`, so a TimeSensor's "
            "fraction_changed could not be routed to it."
        ),
        "corrected_in": "unresolved (UOM 2026-11-08)",
        "evidence": (
            "X3dUnifiedObjectModel-4.1.xml HAnimPose set_fraction type=SFTime vs "
            "ISO/IEC 19775-1 v4.1 CD §26.3.5 HAnimPose field table "
            "`SFFloat [in] set_fraction`."
        ),
    },
    {
        "version": "4.1",
        "nodes": ["NurbsSet"],
        "field": "bboxDisplay",
        "attr": "default",
        "from": "false",
        "to": "true",
        "type": "SFBool",
        "reason": (
            "X3D 4.1 UOM deviation: NurbsSet.bboxDisplay takes X3DBoundedObject's "
            "default FALSE (10.3.1), but the NurbsSet signature in the draft standard "
            "declares `SFBool [in,out] bboxDisplay TRUE`. The runtime follows the "
            "published NurbsSet signature."
        ),
        "corrected_in": "unresolved (UOM 2026-11-08)",
        "evidence": (
            "X3dUnifiedObjectModel-4.1.xml (2026-11-08) NurbsSet bboxDisplay "
            "default=false (inheritedFrom X3DBoundedObject) vs ISO/IEC 19775-1 v4.1 CD "
            "§27.4.8 NurbsSet field table `SFBool [in,out] bboxDisplay TRUE`; every "
            "other X3DBoundedObject signature declares FALSE."
        ),
    },
    {
        "version": "4.1",
        "nodes": ["GaussianSplats"],
        "field": "castShadow",
        "attr": "default",
        "from": "true",
        "to": "false",
        "type": "SFBool",
        "reason": (
            "X3D 4.1 UOM deviation: GaussianSplats.castShadow takes the TRUE default "
            "that Shape uses, but the GaussianSplats signature in the draft standard "
            "declares `SFBool [in,out] castShadow FALSE`. The runtime follows the "
            "published GaussianSplats signature."
        ),
        "corrected_in": "unresolved (UOM 2026-11-08)",
        "evidence": (
            "X3dUnifiedObjectModel-4.1.xml (2026-11-08) GaussianSplats castShadow "
            "default=true vs ISO/IEC 19775-1 v4.1 CD §43.4.1 GaussianSplats field table "
            "`SFBool [in,out] castShadow FALSE`."
        ),
    },
    {
        "version": "4.1",
        "nodes": ["GaussianSplats"],
        "field": "pointerEvents",
        "attr": "default",
        "from": "true",
        "to": "false",
        "type": "SFBool",
        "reason": (
            "X3D 4.1 UOM deviation: GaussianSplats.pointerEvents takes the TRUE default "
            "that Shape uses, but the GaussianSplats signature in the draft standard "
            "declares `SFBool [in,out] pointerEvents FALSE`. The runtime follows the "
            "published GaussianSplats signature."
        ),
        "corrected_in": "unresolved (UOM 2026-11-08)",
        "evidence": (
            "X3dUnifiedObjectModel-4.1.xml (2026-11-08) GaussianSplats pointerEvents "
            "default=true vs ISO/IEC 19775-1 v4.1 CD §43.4.1 GaussianSplats field table "
            "`SFBool [in,out] pointerEvents FALSE`."
        ),
    },
    {
        "version": "4.1",
        "nodes": ["InlineGeometry"],
        "field": "smooth",
        "attr": "accessType",
        "from": "initializeOnly",
        "to": "inputOutput",
        "type": "SFBool",
        "reason": (
            "X3D 4.1 UOM deviation: InlineGeometry.smooth is declared initializeOnly, "
            "but the draft standard declares `SFBool [in,out] smooth TRUE`, so a "
            "scene can route set_smooth to it."
        ),
        "corrected_in": "unresolved (UOM 2026-11-08)",
        "evidence": (
            "X3dUnifiedObjectModel-4.1.xml (2026-11-08) InlineGeometry smooth "
            "accessType=initializeOnly vs ISO/IEC 19775-1 v4.1 CD §9.4.3 InlineGeometry "
            "field table `SFBool [in,out] smooth TRUE`."
        ),
    },
]


# Fields the published standard defines but the vendored UOM omits. Same overlay
# discipline as ERRATA (in-memory, never written back, self-disabling: an addition
# whose field already exists on the node is a no-op), but ERRATA rewrites an existing
# attribute and cannot express "this field is missing". Each record must cite the
# published text; `description` reproduces the standard's own wording, not a paraphrase.
FIELD_ADDITIONS: List[Dict[str, Any]] = [
    {
        "version": "4.0",
        "nodes": ["WaveShaper"],
        "field": "curve",
        "type": "MFFloat",
        "accessType": "inputOutput",
        "default": None,  # the standard's default is the empty array
        "description": (
            "The curve field is an array of floating-point numbers describing the "
            "distortion to apply."
        ),
        "source": (
            "ISO/IEC 19775-1 (X3D v4.0) §16.4.21 WaveShaper: "
            "`MFFloat [in,out] curve [] [-1,-1]`"
        ),
        "source_url": (
            "https://www.web3d.org/specifications/X3Dv4/ISO-IEC19775-1v4-IS/"
            "Part01/components/sound.html"
        ),
        "reason": (
            "X3D 4.0 UOM omission: WaveShaper declares `oversample` but not `curve`, "
            "so a scene cannot author the transfer curve and the corpus audit flags "
            "WaveShaper.curve as FIELD_UNKNOWN_FOR_NODE."
        ),
        "evidence": (
            "X3dUnifiedObjectModel-4.0.xml ConcreteNode WaveShaper has no `curve` field; "
            "the standard's field table for the same node (the UOM's own "
            "specificationUrl) lists it as MFFloat [in,out]."
        ),
        "corrected_in": "4.1",  # the 4.1 UOM declares it; the guard keeps 4.1 a no-op
    },    {
        "version": "4.1",
        "nodes": ["TimeSensor"],
        "field": "cycleComplete",
        "type": "SFBool",
        "accessType": "outputOnly",
        "default": None,  # outputOnly: the standard gives no initial value
        "description": (
            "The cycleComplete event is only generated at the end of every cycle."
        ),
        "source": (
            "ISO/IEC 19775-1 (X3D v4.1 CD) §8.4.1 TimeSensor: "
            "`SFBool [out] cycleComplete`"
        ),
        "source_url": (
            "https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/time.html"
        ),
        "reason": (
            "X3D 4.1 UOM omission: the draft standard adds TimeSensor.cycleComplete (Mantis 1551) "
            "but the 2026-11-08 UOM does not declare it yet."
        ),
        "evidence": (
            "X3dUnifiedObjectModel-4.1.xml (2026-11-08) ConcreteNode TimeSensor has no `cycleComplete` "
            "field; the 4.1 CD field table for the node lists it."
        ),
        "corrected_in": "unresolved (UOM 2026-11-08)",
    },
    {
        "version": "4.1",
        "nodes": ["TimeSensor"],
        "field": "cycleCompleteTime",
        "type": "SFTime",
        "accessType": "outputOnly",
        "default": None,  # outputOnly: the standard gives no initial value
        "description": (
            "A cycleCompleteTime outputOnly event is only generated at the end of every cycle."
        ),
        "source": (
            "ISO/IEC 19775-1 (X3D v4.1 CD) §8.4.1 TimeSensor: "
            "`SFTime [out] cycleCompleteTime`"
        ),
        "source_url": (
            "https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/time.html"
        ),
        "reason": (
            "X3D 4.1 UOM omission: the draft standard adds TimeSensor.cycleCompleteTime (Mantis 1551) "
            "but the 2026-11-08 UOM does not declare it yet."
        ),
        "evidence": (
            "X3dUnifiedObjectModel-4.1.xml (2026-11-08) ConcreteNode TimeSensor has no `cycleCompleteTime` "
            "field; the 4.1 CD field table for the node lists it."
        ),
        "corrected_in": "unresolved (UOM 2026-11-08)",
    },
    {
        "version": "4.1",
        "nodes": ["TimeSensor"],
        "field": "cycleCount",
        "type": "SFInt32",
        "accessType": "outputOnly",
        "default": None,  # outputOnly: the standard gives no initial value
        "description": (
            "A cycleCount outputOnly event reports the number of completed cycles in the "
            "current period of operation, and is only generated at the end of every cycle."
        ),
        "source": (
            "ISO/IEC 19775-1 (X3D v4.1 CD) §8.4.1 TimeSensor: "
            "`SFInt32 [out] cycleCount`"
        ),
        "source_url": (
            "https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/time.html"
        ),
        "reason": (
            "X3D 4.1 UOM omission: the draft standard adds TimeSensor.cycleCount (Mantis 1551) "
            "but the 2026-11-08 UOM does not declare it yet."
        ),
        "evidence": (
            "X3dUnifiedObjectModel-4.1.xml (2026-11-08) ConcreteNode TimeSensor has no `cycleCount` "
            "field; the 4.1 CD field table for the node lists it."
        ),
        "corrected_in": "unresolved (UOM 2026-11-08)",
    },
    {
        "version": "4.1",
        "nodes": ["BooleanTrigger"],
        "field": "triggerFalse",
        "type": "SFBool",
        "accessType": "outputOnly",
        "default": None,  # outputOnly: the standard gives no initial value
        "description": (
            "The triggerFalse event is generated when the BooleanTrigger receives a "
            "set_triggerTime event."
        ),
        "source": (
            "ISO/IEC 19775-1 (X3D v4.1 CD) §30.4.4 BooleanTrigger: "
            "`SFBool [out] triggerFalse`"
        ),
        "source_url": (
            "https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/eventUtilities.html"
        ),
        "reason": (
            "X3D 4.1 UOM omission: the draft standard adds BooleanTrigger.triggerFalse (Mantis 1550) "
            "but the 2026-11-08 UOM does not declare it yet."
        ),
        "evidence": (
            "X3dUnifiedObjectModel-4.1.xml (2026-11-08) ConcreteNode BooleanTrigger has no `triggerFalse` "
            "field; the 4.1 CD field table for the node lists it."
        ),
        "corrected_in": "unresolved (UOM 2026-11-08)",
    },
    {
        "version": "4.1",
        "nodes": ["RenderedTexture"],
        "field": "children",
        "type": "MFNode",
        "accessType": "inputOutput",
        "default": None,  # the empty list
        "acceptableNodeTypes": ["X3DBackgroundNode", "X3DFogObject", "X3DViewpointNode",
                                "X3DChildNode"],
        "description": (
            "The children field can include a single specific viewpoint from which to "
            "render to texture. If no X3DViewpointNode is defined, then the currently "
            "bound viewpoint in the scene is used."
        ),
        "source": (
            "ISO/IEC 19775-1 (X3D v4.1 CD) §18.4.7 RenderedTexture: "
            "`MFNode [in,out] children NULL [X3DBackgroundNode,X3DFogObject,X3DViewpointNode,"
            " X3DChildNode]`"
        ),
        "source_url": (
            "https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/texturing.html"
        ),
        "reason": (
            "X3D 4.1 UOM omission: the draft standard gives RenderedTexture a children "
            "field (its viewpoint, background, fog and scene subgraph) but the "
            "2026-11-08 UOM does not declare it, so a RenderedTexture could not name "
            "what it renders."
        ),
        "evidence": (
            "X3dUnifiedObjectModel-4.1.xml (2026-11-08) ConcreteNode RenderedTexture has "
            "no `children` field; the 4.1 CD field table for the node lists it."
        ),
        "corrected_in": "unresolved (UOM 2026-11-08)",
    },
    {
        "version": "4.1",
        "nodes": ["RenderedTexture"],
        "field": "enabled",
        "type": "SFBool",
        "accessType": "inputOutput",
        "default": "true",
        "description": (
            "The enabled field enables and disables node operation."
        ),
        "source": (
            "ISO/IEC 19775-1 (X3D v4.1 CD) §18.4.7 RenderedTexture and §9.3.3 "
            "X3DUrlOutputObject: `SFBool [in,out] enabled TRUE`"
        ),
        "source_url": (
            "https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/texturing.html"
        ),
        "reason": (
            "X3D 4.1 UOM omission: the draft standard's RenderedTexture and "
            "X3DUrlOutputObject declare enabled, but the 2026-11-08 UOM does not."
        ),
        "evidence": (
            "X3dUnifiedObjectModel-4.1.xml (2026-11-08) ConcreteNode RenderedTexture has "
            "no `enabled` field; the 4.1 CD field tables list it."
        ),
        "corrected_in": "unresolved (UOM 2026-11-08)",
    },
    {
        "version": "4.1",
        "nodes": ["RenderedTexture"],
        "field": "isActive",
        "type": "SFBool",
        "accessType": "outputOnly",
        "default": None,
        "description": (
            "The isActive field provides a TRUE event when the data output process "
            "becomes active, and a FALSE event when the data output process is stopped."
        ),
        "source": (
            "ISO/IEC 19775-1 (X3D v4.1 CD) §18.4.7 RenderedTexture and §9.3.3 "
            "X3DUrlOutputObject: `SFBool [out] isActive`"
        ),
        "source_url": (
            "https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/texturing.html"
        ),
        "reason": (
            "X3D 4.1 UOM inconsistency: the 2026-11-08 UOM lists isActive on RenderedTexture "
            "as inherited from X3DUrlOutputObject, but its X3DUrlOutputObject declares only "
            "url, so the inherited field has no declaration and the bindings lacked it."
        ),
        "evidence": (
            "X3dUnifiedObjectModel-4.1.xml (2026-11-08) ConcreteNode RenderedTexture field "
            "isActive inheritedFrom=\"X3DUrlOutputObject\"; AbstractObjectType "
            "X3DUrlOutputObject declares only url."
        ),
        "corrected_in": "unresolved (UOM 2026-11-08)",
    },
    {
        "version": "4.1",
        "nodes": ["PickableGroup"],
        "field": "objectType",
        "type": "MFString",
        "accessType": "inputOutput",
        "default": '"ALL"',
        "description": "The objectType field specifies a set of labels used in the picking process.",
        "source": (
            "ISO/IEC 19775-1 §38.3.1 X3DPickableObject: `MFString [in,out] objectType "
            "\"ALL\" [\"ALL\",\"NONE\",\"TERRAIN\",...]`"
        ),
        "source_url": (
            "https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/picking.html"
        ),
        "reason": (
            "X3D 4.1 UOM inconsistency: the 2026-11-08 UOM lists objectType on PickableGroup "
            "as inherited from X3DPickableObject, but its X3DPickableObject declares only "
            "pickable, so the inherited field has no declaration and the bindings lacked it."
        ),
        "evidence": (
            "X3dUnifiedObjectModel-4.1.xml (2026-11-08) ConcreteNode PickableGroup field "
            "objectType inheritedFrom=\"X3DPickableObject\"; AbstractObjectType "
            "X3DPickableObject declares only pickable."
        ),
        "corrected_in": "unresolved (UOM 2026-11-08)",
    },
    {
        "version": "4.1",
        "nodes": ["Sound"],
        "field": "children",
        "type": "MFNode",
        "accessType": "inputOutput",
        "default": None,
        "acceptableNodeTypes": ["X3DSoundChannelNode", "X3DSoundProcessingNode", "X3DSoundSourceNode"],
        "description": (
            "The children field specifies additional audio-graph sound sources for this node."
        ),
        "source": (
            "ISO/IEC 19775-1 (X3D v4.1 CD) §16.4.17 Sound: "
            "`MFNode [in,out] children NULL [X3DSoundChannelNode, X3DSoundProcessingNode, X3DSoundSourceNode]`"
        ),
        "source_url": "https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/sound.html",
        "reason": (
            "X3D 4.1 UOM omission: SpatialSound declares children but Sound does not, so a "
            "Sound could take its audio only through `source`."
        ),
        "evidence": (
            "X3dUnifiedObjectModel-4.1.xml (2026-11-08) ConcreteNode Sound has no `children` "
            "field; the 4.1 CD field table for the node lists it."
        ),
        "corrected_in": "unresolved (UOM 2026-11-08)",
    },
    {
        "version": "4.1",
        "nodes": ["RenderedTexture"],
        "field": "dimensions",
        "type": "MFInt32",
        "accessType": "inputOutput",
        "default": "128 128 4",
        "description": (
            "The dimensions field sets values for width, height, and number of color components."
        ),
        "source": (
            "ISO/IEC 19775-1 (X3D v4.1 CD) §18.4.7 RenderedTexture: "
            "`MFInt32 [in,out] dimensions [128,128,4] [0,infinity)`"
        ),
        "source_url": "https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/texturing.html",
        "reason": (
            "X3D 4.1 UOM omission: the UOM's RenderedTexture sizes the texture with width, "
            "height and colorDepth, while the draft standard's signature uses dimensions."
        ),
        "evidence": (
            "X3dUnifiedObjectModel-4.1.xml (2026-11-08) ConcreteNode RenderedTexture has no "
            "`dimensions` field; the 4.1 CD field table for the node lists it."
        ),
        "corrected_in": "unresolved (UOM 2026-11-08)",
    },
    {
        "version": "4.1",
        "nodes": ["RenderedTexture"],
        "field": "update",
        "type": "SFString",
        "accessType": "inputOutput",
        "default": "NONE",
        "description": (
            "The update field controls regeneration of the texture, where NONE means no "
            "updates after initialization, NEXT_FRAME_ONLY means a single update, and ALWAYS "
            "means continuous updates."
        ),
        "source": (
            "ISO/IEC 19775-1 (X3D v4.1 CD) §18.4.7 RenderedTexture: "
            "`SFString [in,out] update \"NONE\" [\"NONE\"|\"NEXT_FRAME_ONLY\"|\"ALWAYS\"]`"
        ),
        "source_url": "https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/texturing.html",
        "reason": (
            "X3D 4.1 UOM omission: the UOM's RenderedTexture schedules capture with "
            "singleFrame and updateInterval, while the draft standard's signature uses update."
        ),
        "evidence": (
            "X3dUnifiedObjectModel-4.1.xml (2026-11-08) ConcreteNode RenderedTexture has no "
            "`update` field; the 4.1 CD field table for the node lists it."
        ),
        "corrected_in": "unresolved (UOM 2026-11-08)",
    },
    {
        "version": "4.0",
        "nodes": ["BufferAudioSource"],
        "field": "bufferLength",
        "type": "SFInt32",
        "accessType": "outputOnly",
        "default": None,  # outputOnly
        "description": (
            "The bufferLength field is the length of the PCM audio data in sample frames."
        ),
        "source": (
            "ISO/IEC 19775-1 (X3D v4.0) §16.4.5 BufferAudioSource: "
            "`SFInt32 [out] bufferLength 0 [0,∞)`"
        ),
        "source_url": (
            "https://www.web3d.org/specifications/X3Dv4/ISO-IEC19775-1v4-IS/Part01/components/sound.html"
        ),
        "reason": (
            "X3D 4.0 UOM omission: BufferAudioSource declares `bufferlength` (lower-case l), "
            "so a ROUTE from the standard's `bufferLength` names no field."
        ),
        "evidence": (
            "X3dUnifiedObjectModel-4.0.xml ConcreteNode BufferAudioSource has `bufferlength` and no "
            "`bufferLength` field; the standard's field table for the node lists bufferLength."
        ),
        "corrected_in": "unresolved (UOM 2026-11-08)",
    },
    {
        "version": "4.1",
        "nodes": ["BufferAudioSource"],
        "field": "bufferLength",
        "type": "SFInt32",
        "accessType": "outputOnly",
        "default": None,  # outputOnly
        "description": (
            "The bufferLength field is the length of the PCM audio data in sample frames."
        ),
        "source": (
            "ISO/IEC 19775-1 (X3D v4.1 CD) §16.4.5 BufferAudioSource: "
            "`SFInt32 [out] bufferLength 0 [0,∞)`"
        ),
        "source_url": (
            "https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/sound.html"
        ),
        "reason": (
            "X3D 4.1 UOM omission: BufferAudioSource declares `bufferlength` (lower-case l), "
            "so a ROUTE from the standard's `bufferLength` names no field."
        ),
        "evidence": (
            "X3dUnifiedObjectModel-4.1.xml (2026-11-08) ConcreteNode BufferAudioSource has `bufferlength` and no "
            "`bufferLength` field; the standard's field table for the node lists bufferLength."
        ),
        "corrected_in": "unresolved (UOM 2026-11-08)",
    },
    *(
        {
            "version": version,
            "nodes": ["StreamAudioSource"],
            "field": "channelCount",
            "type": "SFInt32",
            "accessType": "outputOnly",
            "default": None,
            "minInclusive": "0",
            "description": "The number of channels supplied by the current audio stream.",
            "source": f"ISO/IEC 19775-1 (X3D v{version}) §16.4.20 StreamAudioSource: SFInt32 [out] channelCount",
            "source_url": source_url,
            "reason": "The UOM omits the output field declared in the node's field table.",
            "evidence": f"X3dUnifiedObjectModel-{version}.xml ConcreteNode StreamAudioSource lacks channelCount.",
            "corrected_in": "unresolved (UOM 2026-11-08)",
        }
        for version, source_url in (
            ("4.0", "https://www.web3d.org/specifications/X3Dv4/ISO-IEC19775-1v4-IS/Part01/components/sound.html#StreamAudioSource"),
            ("4.1", "https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/sound.html#StreamAudioSource"),
        )
    ),
    *(
        {
            "version": "4.1",
            "nodes": [node],
            "field": field,
            "accessType": "inputOutput",
            "reason": (
                f"X3D 4.1 UOM omission: the draft standard's {node} field table declares "
                f"{field}, but the 2026-12-20 UOM does not."
            ),
            "evidence": (
                f"X3dUnifiedObjectModel-4.1.xml (2026-12-20) ConcreteNode {node} has no "
                f"`{field}` field; the 4.1 CD field table for the node lists it."
            ),
            "source": f"ISO/IEC 19775-1 (X3D v4.1 CD) {clause}: `{row}`",
            "source_url": (
                "https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/"
                f"Part01/components/{page}.html#{node}"
            ),
            "corrected_in": "unresolved (UOM 2026-12-20)",
            **shape,
        }
        for node, field, clause, page, row, shape in (
            ("TimeSensor", "reverse", "§8.4.1 TimeSensor", "time",
             "SFBool [in,out] reverse FALSE",
             {"type": "SFBool", "default": "false",
              "description": "The reverse field, when true, makes fraction_changed 1 minus the "
                             "fraction of the current cycle."}),
            ("HAnimHumanoid", "poses", "§26.3.2 HAnimHumanoid", "hanim",
             "MFNode [in,out] poses [] [HAnimPose]",
             {"type": "MFNode", "default": None, "acceptableNodeTypes": ["HAnimPose"],
              "description": "The poses field holds the HAnimPose nodes of the humanoid."}),
            ("HAnimJoint", "minAngle", "§26.3.3 HAnimJoint", "hanim",
             "SFFloat [in,out] minAngle 0 (-∞,∞)",
             {"type": "SFFloat", "default": "0",
              "description": "The minAngle field is an informational lower limit of the joint angle."}),
            ("HAnimJoint", "maxAngle", "§26.3.3 HAnimJoint", "hanim",
             "SFFloat [in,out] maxAngle 0 (-∞,∞)",
             {"type": "SFFloat", "default": "0",
              "description": "The maxAngle field is an informational upper limit of the joint angle."}),
            ("HAnimSite", "meshVertexIndex", "§26.3.7 HAnimSite", "hanim",
             "SFInt32 [in,out] meshVertexIndex -1 [0,∞) or -1",
             {"type": "SFInt32", "default": "-1", "minInclusive": "-1",
              "description": "The meshVertexIndex field is the index of the mesh vertex at the "
                             "site, or -1 for none."}),
            ("HAnimSite", "purpose", "§26.3.7 HAnimSite", "hanim",
             'SFString [in,out] purpose "" ["TIP", "POINT", "VIEW", "CONNECTION" ...]',
             {"type": "SFString", "default": None,
              "description": "The purpose field states what the site is for. It takes "
                             "precedence over a suffix of the site's name."}),
            ("BoundaryEnhancementVolumeStyle", "surfaceNormals",
             "§41.4.2 BoundaryEnhancementVolumeStyle", "volume",
             "SFNode [in,out] surfaceNormals NULL [X3DTexture3DNode]",
             {"type": "SFNode", "default": "NULL", "acceptableNodeTypes": ["X3DTexture3DNode"],
              "description": "The surfaceNormals field contains a 3D texture with at least "
                             "three component values giving each voxel's surface normal."}),
        )
    ),
]


# Component levels the UOM states differently from the component's support-level
# table in the standard. Same overlay discipline as ERRATA: applied in memory to
# the parsed model (bindings `componentLevel()`, the profile-fit node table and the
# conformance pages), guarded by the UOM's current (component, level), so a
# corrected UOM makes the record a no-op. `table` cites the support-level table
# that places the node; the level is the first one that lists the node.
def _level(node: str, component: str, uom: int, table: int, where: str) -> Dict[str, Any]:
    return {
        "version": "4.1",
        "node": node,
        "component": component,
        "from": uom,
        "to": table,
        "source": f"ISO/IEC 19775-1 {where}",
        "reason": (f"The UOM places {node} at {component} level {uom}; the support-level "
                   f"table first lists it at level {table}."),
        "corrected_in": "unresolved (UOM 2026-11-08)",
    }


COMPONENT_LEVELS: List[Dict[str, Any]] = [
    _level("AcousticProperties", "Shape", 5, 4, "v4.0 and v4.1 CD Table 12.4 (Shape)"),
    _level("PointProperties", "Shape", 5, 3, "v4.0 and v4.1 CD Table 12.4 (Shape)"),
    _level("TwoSidedMaterial", "Shape", 4, 3, "v4.0 and v4.1 CD Table 12.4 (Shape)"),
    _level("EnvironmentLight", "Lighting", 1, 3, "v4.0 and v4.1 CD Table 17.6 (Lighting)"),
    _level("MultiTexture", "Texturing", 2, 3, "v4.0 and v4.1 CD Table 18.11 (Texturing)"),
    _level("MovieTexture", "Texturing", 3, 4, "v4.0 and v4.1 CD Table 18.11 (Texturing)"),
    _level("HAnimMotion", "HAnim", 2, 3, "v4.0 and v4.1 CD Table 26.2 (HAnim)"),
    _level("HAnimPose", "HAnim", 2, 3, "v4.1 CD Table 26.2 (HAnim)"),
    _level("ParticleSystem", "ParticleSystems", 2, 1, "v4.0 and v4.1 CD Table 40.2 (Particle systems)"),
    _level("ComposedVolumeStyle", "VolumeRendering", 3, 2,
           "v4.0 and v4.1 CD Table 41.7 (Volume rendering)"),
    _level("TextureProjector", "TextureProjection", 2, 1,
           "v4.0 and v4.1 CD Table 42.2 (Texture projection)"),
]


def component_levels_for(version: str) -> List[Dict[str, Any]]:
    """The component-level records targeting this version (unfiltered by guard)."""
    return [c for c in COMPONENT_LEVELS if c["version"] == version]


def apply_component_levels(version: str, table: Dict[str, Any]) -> List[Dict[str, Any]]:
    """Correct a `node name -> (component, level)` table IN PLACE; returns those applied.

    A record applies only while the table still holds the UOM's (component, level)."""
    applied: List[Dict[str, Any]] = []
    for c in component_levels_for(version):
        if tuple(table.get(c["node"], ())) != (c["component"], c["from"]):
            continue  # guard miss: self-disabling no-op
        table[c["node"]] = (c["component"], c["to"])
        applied.append(c)
    return applied


def apply_component_levels_model(version: str, nodes: Dict[str, Any]) -> List[Dict[str, Any]]:
    """Correct `component.level` on the generator's parsed model (name -> X3DNode)
    IN PLACE, with the same guard as apply_component_levels."""
    applied: List[Dict[str, Any]] = []
    for c in component_levels_for(version):
        info = getattr(nodes.get(c["node"]), "component", None)
        if info is None or (info.name, info.level) != (c["component"], c["from"]):
            continue
        info.level = c["to"]
        applied.append(c)
    return applied


def apply_texture3d_inheritance_model(version: str, nodes: Dict[str, Any]) -> bool:
    """Apply the §33.3.1 base type from the X3D 4.0 standard and 4.1 CD.

    Both vendored UOM editions bypass X3DSingleTextureNode. Preserve the source
    XML and correct the generated interface graph when it contains that error.
    """
    texture = nodes.get("X3DTexture3DNode")
    if (version not in {"4.0", "4.1"} or texture is None
            or texture.base_type != "X3DTextureNode"
            or "X3DSingleTextureNode" not in nodes):
        return False
    texture.base_type = "X3DSingleTextureNode"
    return True


def additions_for(version: str) -> List[Dict[str, Any]]:
    """The field-addition records targeting this version (unfiltered by guard)."""
    return [a for a in FIELD_ADDITIONS if a["version"] == version]


def apply_field_additions_manifest(version: str, nodes: Dict[str, Any]) -> List[Dict[str, Any]]:
    """Add omitted fields to a manifest `nodes` dict IN PLACE; returns those applied.

    A node that is absent, or already has the field, is skipped (self-disabling).
    Field records use the manifest shape written by conformance.manifest."""
    applied: List[Dict[str, Any]] = []
    for a in additions_for(version):
        for node_name in a["nodes"]:
            fields = nodes.get(node_name, {}).get("fields")
            if fields is None or a["field"] in fields:
                continue
            fields[a["field"]] = {
                "acceptableNodeTypes": a.get("acceptableNodeTypes"),
                "accessType": a["accessType"],
                "default": a["default"],
                "maxInclusive": a.get("maxInclusive"),
                "minInclusive": a.get("minInclusive"),
                "simpleType": None,
                "type": a["type"],
            }
            applied.append({**a, "node": node_name})
    return applied


def apply_field_additions_model(version: str, nodes: Dict[str, Any]) -> List[Dict[str, Any]]:
    """Add omitted fields to the generator's parsed model (name -> X3DNode) IN PLACE.

    The field is inserted in name order among the node's own fields, matching the
    UOM's alphabetical layout, so regenerating after upstream fixes the UOM is a no-op.
    Returns the additions applied; a node that already has the field as its own is
    skipped. A field the UOM lists as inherited from a type that does not declare it
    (RenderedTexture.isActive from X3DUrlOutputObject) becomes the node's own field."""
    from x3d_cpp_gen.emit.naming import sanitize_field_name
    from x3d_cpp_gen.parser import X3DField

    applied: List[Dict[str, Any]] = []
    for a in additions_for(version):
        for node_name in a["nodes"]:
            node = nodes.get(node_name)
            if node is None:
                continue
            existing = next((f for f in node.fields
                             if f.x3d_name == a["field"] or f.name == a["field"]), None)
            if existing is not None:
                if existing.inherited_from is not None:
                    existing.inherited_from = None
                    applied.append({**a, "node": node_name})
                continue
            new = X3DField(
                name=sanitize_field_name(a["field"]),
                x3d_name=a["field"],
                type=a["type"],
                accessType=a["accessType"],
                default=a["default"],
                description=a["description"],
                min_inclusive=a.get("minInclusive"),
                max_inclusive=a.get("maxInclusive"),
                acceptable_node_types=a.get("acceptableNodeTypes"),
            )
            at = next((i for i, f in enumerate(node.fields)
                       if f.inherited_from is None and (f.x3d_name or f.name).lower() > a["field"].lower()),
                      len(node.fields))
            node.fields.insert(at, new)
            applied.append({**a, "node": node_name})
    return applied


def apply_errata_model(version: str, nodes: Dict[str, Any]) -> List[Dict[str, Any]]:
    """Apply this version's field errata to the generator's parsed model
    (name -> X3DNode) IN PLACE, with the same guards as
    apply_errata.

    The bindings then carry the corrected field while the vendored XML stays
    byte-faithful. Returns the corrections applied."""
    applied: List[Dict[str, Any]] = []
    model_attrs = {
        "type": "type",
        "accessType": "accessType",
        "default": "default",
        "acceptableNodeTypes": "acceptable_node_types",
        "minInclusive": "min_inclusive",
        "maxInclusive": "max_inclusive",
    }
    for e in errata_for(version):
        attr = model_attrs.get(e["attr"])
        if attr is None:
            continue
        for node_name in e["nodes"]:
            node = nodes.get(node_name)
            if node is None:
                continue
            for f in node.fields:
                if (f.x3d_name or f.name) != e["field"]:
                    continue
                if "type" in e and e["attr"] != "type" and f.type != e["type"]:
                    continue
                if getattr(f, attr) != e["from"]:
                    continue  # guard miss: self-disabling no-op
                setattr(f, attr, e["to"])
                applied.append({**e, "node": node_name})
    return applied


def errata_for(version: str) -> List[Dict[str, Any]]:
    """The erratum records targeting this version's manifest (unfiltered by guard)."""
    return [e for e in ERRATA if e["version"] == version]


def apply_errata(version: str, nodes: Dict[str, Any]) -> List[Dict[str, Any]]:
    """Apply this version's errata to a manifest `nodes` dict IN PLACE.

    Returns the list of corrections actually applied (guard matched). An erratum
    whose guard misses (field absent, value already corrected, or type mismatch)
    applies nothing and is omitted from the result — keeping the overlay safe and
    self-disabling.
    """
    applied: List[Dict[str, Any]] = []
    for e in errata_for(version):
        for node_name in e["nodes"]:
            field = nodes.get(node_name, {}).get("fields", {}).get(e["field"])
            if field is None:
                continue
            if "type" in e and field.get("type") != e["type"]:
                continue
            if field.get(e["attr"]) != e["from"]:
                continue  # guard miss → self-disabling no-op
            field[e["attr"]] = e["to"]
            applied.append({**e, "node": node_name})
    return applied
