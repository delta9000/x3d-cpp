"""Keep a renderer's draw list in step with a running scene.

    python draw_feed.py [scene.x3d]

Each frame applies one delta, so an idle scene costs nothing. A real renderer
uploads the arrays where this one counts them.
"""
import sys

from x3d_c import Library

SPINNER = """<X3D profile="Interactive" version="4.0"><Scene>
  <DirectionalLight direction="0 0 -1"/>
  <TimeSensor DEF="Clock" cycleInterval="2" loop="true"/>
  <PositionInterpolator DEF="Slide" key="0 0.5 1" keyValue="-1 0 0, 1 0 0, -1 0 0"/>
  <Transform DEF="Box"><Shape>
    <Appearance><Material diffuseColor="0.8 0.2 0.1"/></Appearance><Box/></Shape></Transform>
  <Transform translation="0 -2 0"><Shape><Box size="8 0.1 8"/></Shape></Transform>
  <ROUTE fromNode="Clock" fromField="fraction_changed" toNode="Slide" toField="set_fraction"/>
  <ROUTE fromNode="Slide" fromField="value_changed" toNode="Box" toField="set_translation"/>
</Scene></X3D>"""


class DrawList:
    def __init__(self, scene):
        self.scene = scene
        self.meshes, self.materials, self.matrices = {}, {}, {}
        self.uploads = 0

    def apply(self, changes):
        """Bring the list up to date with a snapshot or delta."""
        for item in changes.removed:  # Before the additions, which can reuse an ID.
            del self.meshes[item], self.materials[item], self.matrices[item]
        for item in changes.added + changes.updated_geometry + changes.updated_skin_pose:
            self.meshes[item] = self.scene.item_mesh(item, deformed=True)
            self.uploads += 1
        for item in changes.added + changes.updated_material:
            self.materials[item] = self.scene.item_material(item)
        for item in changes.added + changes.updated_transform:
            self.matrices[item] = self.scene.item_transform(item)


def main():
    library = Library()
    with (library.load_file(sys.argv[1]) if sys.argv[1:] else library.load_string(SPINNER)) as scene:
        scene.tick(0)
        draws = DrawList(scene)
        draws.apply(scene.snapshot())
        for frame in range(1, 61):
            scene.tick(frame / 60)
            draws.apply(scene.delta())
            # Draw here with scene.camera(), scene.lights() and scene.environment().
        for item in scene.item_order():  # The order to draw them in.
            mesh = draws.meshes[item]
            x, y, z = draws.matrices[item][12:15]
            print(f"placement {item}: {mesh.vertex_count} vertices at ({x:.2f}, {y:.2f}, {z:.2f})")
        print(f"{draws.uploads} mesh uploads in 60 frames")


if __name__ == "__main__":
    main()
