"""Extract the original Xbox loading artwork to a 512x512 RGB565 texture."""
from pathlib import Path
import numpy as np
from PIL import Image
import halotags as ht
from convert_bitmaps import decode


def main():
    game = ht.load_map("a10")
    tag = next(t for t in game.find("bitm") if t.path == r"ui\shell\bitmaps\loading")
    source = decode(game, tag.node["bitmap data"][0])
    if source is None or source.size != (1024, 512):
        raise ValueError("Unexpected Xbox loading bitmap")
    # Xbox's 640x480 screen occupies the top-left of the padded texture.
    image = source.crop((0, 0, 640, 480)).resize((512, 512), Image.Resampling.LANCZOS)
    rgb = np.asarray(image.convert("RGB"), dtype=np.uint16)
    pixels = ((rgb[..., 0] >> 3) << 11) | ((rgb[..., 1] >> 2) << 5) | (rgb[..., 2] >> 3)
    output = Path(__file__).resolve().parents[2] / "assets_build/menu/loading.rgb565"
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_bytes(pixels.astype("<u2").tobytes())
    print(f"Original Xbox loading artwork: {output}")


if __name__ == "__main__":
    main()
