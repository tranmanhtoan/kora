#!/usr/bin/env python3
"""Put the pinned ONNX Runtime and PDFium libraries and their licences into a UCRT64 toolchain."""
import argparse
import hashlib
import shutil
import sys
import tarfile
import tempfile
import urllib.request
import zipfile
from pathlib import Path

# name, address, sha256, top folder of the archive, library in it
LIBRARIES = [
    ("onnxruntime",
     "https://github.com/microsoft/onnxruntime/releases/download/v1.32.0/onnxruntime-win-x64-1.32.0.zip",
     "aaa1d04fcf86bd31e84b90bc0cbde80e632bd0720dcc5d8ba05c4fe45c09d127",
     "onnxruntime-win-x64-1.32.0/", "lib/onnxruntime.dll"),
    ("pdfium",
     "https://github.com/bblanchon/pdfium-binaries/releases/download/chromium%2F8230/pdfium-win-x64.tgz",
     "87e9e231c61305fb571cd18e2fa19f9d95a2f3604bd2214a82153da9bfaebdfa",
     "", "bin/pdfium.dll"),
]


def fetch(url, digest, cache):
    path = cache / url.rsplit("/", 1)[1]
    if not path.is_file():
        print(f"Downloading {url}")
        part = path.with_name(path.name + ".part")
        with urllib.request.urlopen(url) as response, part.open("wb") as out:
            shutil.copyfileobj(response, out)
        part.replace(path)
    actual = hashlib.sha256(path.read_bytes()).hexdigest()
    if actual != digest:
        sys.exit(f"{path}: sha256 is {actual}, expected {digest}")
    return path


def members(archive):
    if archive.suffix == ".zip":
        with zipfile.ZipFile(archive) as z:
            for info in z.infolist():
                if not info.is_dir():
                    yield info.filename, z.open(info)
        return
    with tarfile.open(archive) as t:
        for info in t:
            if info.isfile():
                yield info.name, t.extractfile(info)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("toolchain", type=Path, help="UCRT64 prefix")
    parser.add_argument("--cache", type=Path, default=Path(tempfile.gettempdir()) / "nola-libs",
                        help="where the archives are kept")
    args = parser.parse_args()
    if not (args.toolchain / "bin").is_dir():
        sys.exit(f"No bin folder in {args.toolchain}")
    args.cache.mkdir(parents=True, exist_ok=True)
    for name, url, digest, top, library in LIBRARIES:
        licenses = args.toolchain / "share/licenses" / name
        licenses.mkdir(parents=True, exist_ok=True)
        for member, data in members(fetch(url, digest, args.cache)):
            member = member.removeprefix(top)
            if member == library:
                target = args.toolchain / "bin" / Path(member).name
            elif member in ("LICENSE", "ThirdPartyNotices.txt") or member.startswith("licenses/"):
                target = licenses / Path(member).name
            else:
                continue
            with data, target.open("wb") as out:
                shutil.copyfileobj(data, out)
        print(f"{name} is in {args.toolchain}")


if __name__ == "__main__":
    main()
