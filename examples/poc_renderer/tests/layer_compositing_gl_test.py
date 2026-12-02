"""Check the layer compositor through the software GL framebuffer."""
import sys
from pathlib import Path
from tempfile import TemporaryDirectory

from gl_test_helpers import pixels, render


def check(renderer, scene, output, samples, *options):
    output.unlink(missing_ok=True)
    render(renderer, scene, output, *options)
    width, height, data = pixels(output)
    assert len(data) == width * height * 3
    for x, y, expected in samples:
        offset = (int(y * height) * width + int(x * width)) * 3
        actual = tuple(data[offset:offset + 3])
        assert all(abs(a - e) <= 2 for a, e in zip(actual, expected)), (
            scene.name, x, y, actual, expected
        )


def main(renderer, fixture):
    main_xml = fixture.read_text()
    red, green, blue = (255, 0, 0), (0, 255, 0), (0, 0, 255)
    yellow, cyan = (255, 255, 0), (0, 255, 255)
    overlay = "<Background skyColor='0 0 1'/>"
    assert main_xml.count(overlay) == 1
    with TemporaryDirectory() as directory:
        directory = Path(directory)
        output = directory / "frame.ppm"

        samples = [(0.499, 0.5, green), (0.5, 0.5, yellow), (0.75, 0.2, blue)]
        check(renderer, fixture, output, samples)
        check(renderer, fixture, output, samples, "--front")
        nested = main_xml.replace(
            "<Transform translation='6 0 0'>",
            "<Viewport containerField='children' clipBoundary='0 1 0.5 1'>"
            "<Transform translation='6 0 0'>",
        ).replace("</LayoutLayer>", "</Viewport></LayoutLayer>")
        variants = [
            ("active", main_xml.replace("activeLayer='1'", "activeLayer='2'"), samples),
            ("reversed", main_xml.replace("order='1 2'", "order='2 1'"),
             [(0.75, 0.5, green), (0.75, 0.2, red)]),
            ("no-background", main_xml.replace(overlay, ""),
             [(0.499, 0.5, green), (0.5, 0.5, yellow),
              (0.75, 0.38, green), (0.75, 0.2, red)]),
            ("background-opacity", main_xml.replace(
                overlay, "<TextureBackground skyColor='0 0 1' transparency='0.5'/>"),
             [(0.75, 0.2, (128, 0, 128))]),
            ("fog", main_xml.replace(overlay, overlay + "<Fog color='0 1 1' visibilityRange='1'/>"),
             [(0.499, 0.5, green), (0.5, 0.5, cyan)]),
            ("visibility-limit", main_xml.replace(overlay, overlay + "<NavigationInfo visibilityLimit='5'/>"),
             [(0.499, 0.5, green), (0.5, 0.5, blue)]),
            ("repeat", main_xml.replace("order='1 2'", "order='1 2 99 2'").replace(
                overlay, "<TextureBackground skyColor='0 0 1' transparency='0.5'/>"),
             [(0.75, 0.2, (64, 0, 192))]),
            ("invisible", main_xml.replace("<LayoutLayer>", "<LayoutLayer visible='false'>"),
             [(0.75, 0.5, green), (0.75, 0.2, red)]),
            ("root-only", main_xml.replace("order='1 2'", "order='0'"),
             [(0.25, 0.5, (255, 0, 255)), (0.75, 0.5, (255, 0, 255))]),
            ("reuse", main_xml.replace("order='1 2'", "order='2 3'").replace(
                "<Layer>", "<Layer DEF='World'>").replace("</LayerSet>", "<Layer USE='World'/></LayerSet>"),
             [(0.75, 0.5, green), (0.75, 0.2, red)]),
            ("unlimited", main_xml.replace("position='6 0 10'", "position='6 0 30000' nearDistance='12000'"),
             [(0.75, 0.5, yellow)]),
            ("nested-viewport", nested,
             [(0.75, 0.25, yellow), (0.51, 0.25, blue), (0.75, 0.5, blue)]),
        ]
        for name, xml, expected in variants:
            scene = directory / f"{name}.x3d"
            scene.write_text(xml)
            check(renderer, scene, output, expected)
    print("Layer compositing screenshots match expected colors")


if __name__ == "__main__":
    main(Path(sys.argv[1]), Path(sys.argv[2]))
