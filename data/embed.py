"""Bundle CSS and icons. Pre-render SVGs when librsvg is available at build time."""
import json
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

try:
    import gi
    gi.require_version("Rsvg", "2.0")
    from gi.repository import Rsvg
except (ImportError, ValueError):
    Rsvg = None

css, icons, header = map(Path, sys.argv[1:])
ET.register_namespace("", "http://www.w3.org/2000/svg")
root = ET.parse(icons).getroot()
with header.open("w") as out:
    print("static const char style[] =", json.dumps(css.read_text()), ";", file=out)
    print("static const struct { const char *name, *svg, *pixels; } icons[] = {", file=out)
    for path in root:
        svg = ET.Element(root.tag, root.attrib)
        svg.append(path)
        source = ET.tostring(svg, encoding="unicode")
        pixels = "NULL"
        if Rsvg:
            image = Rsvg.Handle.new_from_data(source.encode()).get_pixbuf()
            assert image.get_width() == image.get_height() == 32 and image.get_rowstride() == 128
            pixels = '"' + "".join(f"\\{byte:03o}" for byte in image.get_pixels()) + '"'
        print("{", json.dumps(path.get("id")), ",", json.dumps(source), ",", pixels, "},", file=out)
    print("{0,0,0}};", file=out)
