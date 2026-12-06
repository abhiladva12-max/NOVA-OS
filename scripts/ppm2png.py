#!/usr/bin/env python3
"""Convert .ppm screenshots to .png if Pillow is installed (optional)."""
import sys
try:
    from PIL import Image
except ImportError:
    sys.exit("Pillow not installed; screenshots stay in .ppm format")
for path in sys.argv[1:]:
    Image.open(path).save(path.rsplit(".", 1)[0] + ".png")
