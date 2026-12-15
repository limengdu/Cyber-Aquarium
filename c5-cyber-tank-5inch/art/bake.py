"""Bake the native RGB565 backdrop and alpha sprite atlas on macOS."""
from pathlib import Path
from subprocess import run
from tempfile import TemporaryDirectory
import zlib

root = Path(__file__).resolve().parent.parent
with TemporaryDirectory() as tmp:
    scratch = Path(tmp)
    tool = str(scratch / "export")
    run(["swiftc", "-module-cache-path", str(scratch / "module"),
         str(root / "art/lagoon.swift"), "-o", tool], check=True)
    run([tool, tmp], check=True)
    atlas = (scratch / "lagoon.raw").read_bytes()
    package = zlib.compress(atlas, 9)
    (root / "main/lagoon.pack").write_bytes(package)
    (root / "main/lagoon_art.h").write_bytes((scratch / "lagoon_art.h").read_bytes())
    print(f"Atlas {len(atlas)} bytes, flash {len(package)} bytes")
