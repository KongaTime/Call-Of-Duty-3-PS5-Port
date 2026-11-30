"""Stage the build inputs from a supported Xbox 360 disc image."""

import argparse
import hashlib
import json
from pathlib import Path

from xdvdfs import inspect

ROOT = Path(__file__).resolve().parents[1]


def prepare(image):
    supported = json.loads(
        (ROOT / "config/supported-disc.json").read_text(encoding="utf-8")
    )["executables"]
    report = inspect(image)
    entries = {entry["path"].casefold(): entry for entry in report["files"]}
    with image.open("rb") as disc:
        binaries = {}
        for name, expected in supported.items():
            entry = entries.get(name.casefold())
            if not entry or entry.get("magic") != "XEX2" or entry["size"] != expected["size"]:
                raise ValueError(f"Missing or incompatible executable {name}")
            disc.seek(entry["offset"])
            data = disc.read(entry["size"])
            if hashlib.sha256(data).hexdigest() != expected["sha256"]:
                raise ValueError(f"Unsupported executable revision for {name}")
            binaries[name] = data

    for name, data in binaries.items():
        destination = ROOT / "game" / name
        destination.parent.mkdir(parents=True, exist_ok=True)
        if destination.exists() and destination.read_bytes() == data:
            continue
        temporary = destination.with_suffix(destination.suffix + ".tmp")
        temporary.write_bytes(data)
        temporary.replace(destination)
    print(f"Verified and staged {len(binaries)} build inputs.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    args = parser.parse_args()
    try:
        prepare(args.image)
    except (OSError, ValueError) as error:
        parser.exit(1, f"{error}\n")
