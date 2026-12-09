"""Placement and visibility of volume descriptors (X3D 4.0 clause 41)."""

from .framework import FrameCheck, Model, Prediction, Rule, Send, encode


class VolumeBounds(Model):
    root = "Transform"
    covers = ("V.dimensions", "V.visible")
    ticks = 6
    feed_ticks = (0, 2, 3, 5)
    rules = {
        "local-bounds": Rule("41.3.2", "Each volume is centred on its local origin "
                             "and has half-extents given by half of dimensions."),
        "transformed-bounds": Rule("41.2.2.1", "The placement's local bounds are "
                                   "transformed by the enclosing scene graph."),
        "hidden": Rule("10.3.1", "A volume with visible FALSE contributes no rendered placement."),
    }

    def configure(self, rng):
        self.centre = tuple(rng.randrange(-3, 4) for _ in range(3))
        self.scale = tuple(rng.choice((0.25, 0.5, 1.0, 2.0)) for _ in range(3))
        self.initial = tuple(rng.choice((0.5, 1.0, 2.0, 3.5)) for _ in range(3))
        resized = tuple(rng.choice((0.0, 0.5, 1.25, 4.0)) for _ in range(3))
        self.sends.extend((Send(2, "V.set_dimensions", "SFVec3f", resized),
                           Send(3, "V.set_visible", "SFBool", False),
                           Send(5, "V.set_visible", "SFBool", True)))

    def xml(self, name):
        return (
            f'<Transform DEF="{name}" translation="{encode("SFVec3f", self.centre)}" '
            f'scale="{encode("SFVec3f", self.scale)}">'
            f'<{self.node} DEF="{name}_V" dimensions="{encode("SFVec3f", self.initial)}">'
            '<PixelTexture3D containerField="voxels" image="1 1 1 1 255"/>'
            f'</{self.node}></Transform>'
        )

    def predict(self, sends):
        prediction = Prediction()
        dimensions = self.initial
        visible = True
        pending = {send.tick: send for send in sends}
        for tick in self.feed_ticks:
            send = pending.get(tick)
            if send and send.field == "V.set_dimensions":
                dimensions = send.value
            elif send:
                visible = send.value
            if not visible:
                prediction.frames[tick] = [
                    FrameCheck("V", "hidden", "no visible volume", lambda item: not item),
                ]
                continue
            half = tuple(d / 2 for d in dimensions)
            local = [(-d) for d in half], list(half)
            world = ([c - d * s for c, d, s in zip(self.centre, half, self.scale)],
                     [c + d * s for c, d, s in zip(self.centre, half, self.scale)])
            prediction.frames[tick] = [
                FrameCheck("V", "local-bounds", str(local), lambda item, bounds=local:
                           (item.get("boundsMin"), item.get("boundsMax")) == bounds),
                FrameCheck("V", "transformed-bounds", str(world), lambda item, bounds=world:
                           (item.get("worldMin"), item.get("worldMax")) == bounds),
            ]
        return prediction


class VolumePlacement(VolumeBounds):
    node = "VolumeData"
    parts = {"V": "VolumeData"}


class IsoSurfacePlacement(VolumeBounds):
    node = "IsoSurfaceVolumeData"
    parts = {"V": "IsoSurfaceVolumeData"}


class SegmentedPlacement(VolumeBounds):
    node = "SegmentedVolumeData"
    parts = {"V": "SegmentedVolumeData"}


MODELS = [VolumePlacement, IsoSurfacePlacement, SegmentedPlacement]
