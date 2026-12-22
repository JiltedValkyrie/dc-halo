#!/usr/bin/env python3
"""Say whether two .dcactor packages hold the same content: exit 0 when they do, 1 when not.

    python tools/assets/dcactor_same.py A.dcactor B.dcactor

The zip and PNG bytes depend on the zlib build and the system that wrote them, so equal packages
made on two systems can differ byte for byte. Compared here: the entry names and their order,
every file's bytes, and for a PNG its mode, size, metadata and pixels.
"""
import io
import sys
import zipfile

from PIL import Image


def picture(data):
    with Image.open(io.BytesIO(data)) as image:
        image.load()
        return image.mode, image.size, image.info, image.getpalette(), image.tobytes()


def difference(first, second):
    """The first difference in words, or '' when the packages hold the same content."""
    with zipfile.ZipFile(first) as a, zipfile.ZipFile(second) as b:
        if a.namelist() != b.namelist():
            return "the file lists differ"
        for name in a.namelist():
            one, two = a.read(name), b.read(name)
            if one == two:
                continue
            if not name.endswith(".png") or picture(one) != picture(two):
                return f"{name} differs"
    return ""


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    problem = difference(sys.argv[1], sys.argv[2])
    if problem:
        print(f"dcactor_same: {problem}")
    return 1 if problem else 0


if __name__ == "__main__":
    sys.exit(main())
