"""Render the brand PNGs from their SVG sources.

The SVGs are the sources: `logo/logo.svg` (the icon), `banner/banner-readme.svg`
and `social/social-preview.svg`. Edit them, then run from the repository root:

    uvx --with resvg_py --with pillow --with font-source-sans-pro python media/render_brand.py

It writes the logo exports and favicon, the banner and social preview PNGs,
the Discord bot avatars and the Device interface icons (`firmware/web/icon*`).
Pass the path of an `ha-catwandconnect` clone to also refresh its `brand/`
images and its README banner (`media/banner.png`).
"""
import io
import os
import shutil
import sys

import font_source_sans_pro
import resvg_py
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MEDIA = os.path.join(ROOT, "media")
FONT_DIR = os.path.join(os.path.dirname(font_source_sans_pro.__file__), "files")
FONTS = [os.path.join(FONT_DIR, f"SourceSansPro-{w}.ttf") for w in ("Black", "Semibold", "Regular")]


def render(svg_path, width, height):
    data = resvg_py.svg_to_bytes(svg_path=svg_path, width=width, height=height,
                                 font_files=FONTS, skip_system_fonts=True)
    return Image.open(io.BytesIO(bytes(data))).convert("RGBA")


def save(image, path):
    image.save(path, optimize=True)
    print(os.path.relpath(path, ROOT))


def main():
    logo = os.path.join(MEDIA, "logo", "logo.svg")
    for size in (16, 32, 180, 512):
        save(render(logo, size, size), os.path.join(MEDIA, "logo", f"logo-{size}.png"))
    favicon = os.path.join(MEDIA, "logo", "favicon.ico")
    render(logo, 256, 256).save(favicon, sizes=[(16, 16), (32, 32), (48, 48)])
    print(os.path.relpath(favicon, ROOT))

    # Rendered at twice the size so the README banner stays sharp on HiDPI screens.
    save(render(os.path.join(MEDIA, "banner", "banner-readme.svg"), 2400, 630),
         os.path.join(MEDIA, "banner", "banner-readme.png"))
    save(render(os.path.join(MEDIA, "social", "social-preview.svg"), 1280, 640),
         os.path.join(MEDIA, "social", "social-preview.png"))

    for role in ("admin", "support"):
        base = os.path.join(MEDIA, "discord", f"discord-{role}-512")
        save(render(base + ".svg", 512, 512), base + ".png")

    web = os.path.join(ROOT, "firmware", "web")
    shutil.copyfile(logo, os.path.join(web, "icon.svg"))
    for size in (180, 192, 512):
        save(render(logo, size, size), os.path.join(web, f"icon-{size}.png"))

    if len(sys.argv) > 1:
        brand = os.path.join(sys.argv[1], "custom_components", "catwandconnect", "brand")
        for name, size in (("icon.png", 256), ("icon@2x.png", 512), ("logo.png", 256), ("logo@2x.png", 512)):
            save(render(logo, size, size), os.path.join(brand, name))
        # The integration's README shows the same banner.
        banner = os.path.join(sys.argv[1], "media", "banner.png")
        shutil.copyfile(os.path.join(MEDIA, "banner", "banner-readme.png"), banner)
        print(banner)


if __name__ == "__main__":
    main()
