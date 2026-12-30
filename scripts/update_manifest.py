#!/usr/bin/env python3
import argparse
import base64
import hashlib
import json
import os
import re
import subprocess
import sys
import tempfile
import time
import unicodedata
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
MAX_BYTES = 64 * 1024


def openssl(*args):
    result = subprocess.run(["openssl", *args], stdout=subprocess.PIPE)
    if result.returncode != 0:
        sys.exit("openssl failed")
    return result.stdout


def passphrase_args():
    name = "NOZA_UPDATE_KEY_PASSPHRASE"
    return ["-passin", f"env:{name}"] if os.environ.get(name) else []


def public_key(key):
    der = openssl("pkey", "-in", str(key), *passphrase_args(), "-pubout", "-outform", "DER")
    return base64.b64encode(der[-32:]).decode()


def keygen(args):
    out = args.out.resolve()
    if out.is_relative_to(REPO):
        sys.exit("keep the private key outside the repository")
    if out.exists():
        sys.exit(f"{out} already exists")
    old_umask = os.umask(0o077)
    try:
        encrypt = ["-aes-256-cbc"] if args.encrypt else []
        openssl("genpkey", "-algorithm", "ed25519", *encrypt, "-out", str(out))
    finally:
        os.umask(old_umask)
    print(public_key(out))


def package(spec):
    match = re.fullmatch(r"([^:]+):([^:]+):(.+?):([a-z]+://.*)", spec)
    if not match:
        sys.exit(f"--file needs kind:arch:path:url, got {spec}")
    kind, arch, path, url = match.groups()
    if not url.startswith("https://"):
        sys.exit(f"download address must be https: {url}")
    digest = hashlib.sha256()
    size = 0
    with open(path, "rb") as source:
        while chunk := source.read(1 << 20):
            digest.update(chunk)
            size += len(chunk)
    return {"kind": kind, "arch": arch, "url": url, "size": size, "sha256": digest.hexdigest()}


def create(args):
    manifest = {
        "format": 1,
        "sequence": args.sequence,
        "expires": int(time.time()) + args.days * 86400,
        "version": args.version,
        "minimumVersion": args.minimum_version,
        "page": args.page,
        "notes": {
            "vi": unicodedata.normalize("NFC", args.notes_vi),
            "en": unicodedata.normalize("NFC", args.notes_en),
        },
        "files": [package(spec) for spec in args.file],
        "disabledEndpoints": args.disable,
    }
    body = (json.dumps(manifest, ensure_ascii=False, indent=2) + "\n").encode()
    if len(body) > MAX_BYTES:
        sys.exit("manifest is larger than the app accepts")
    args.out.write_bytes(body)


def sign(args):
    signature = args.manifest.with_name(args.manifest.name + ".sig")
    openssl("pkeyutl", "-sign", "-rawin", "-inkey", str(args.key), *passphrase_args(),
            "-in", str(args.manifest), "-out", str(signature))
    with tempfile.TemporaryDirectory() as work:
        public = Path(work) / "public.pem"
        openssl("pkey", "-in", str(args.key), *passphrase_args(), "-pubout", "-out", str(public))
        openssl("pkeyutl", "-verify", "-rawin", "-pubin", "-inkey", str(public),
                "-in", str(args.manifest), "-sigfile", str(signature))


def main():
    parser = argparse.ArgumentParser(
        description="Create and sign update manifests. Publish the manifest and its .sig file side by side. "
                    "Set NOZA_UPDATE_KEY_PASSPHRASE to unlock an encrypted key without a prompt.")
    commands = parser.add_subparsers(required=True)

    command = commands.add_parser("keygen", help="new private key; prints the public key for NOZA_UPDATE_PUBLIC_KEY")
    command.add_argument("--out", type=Path, required=True)
    command.add_argument("--encrypt", action="store_true", help="protect the key with a passphrase")
    command.set_defaults(run=keygen)

    command = commands.add_parser("public", help="print the public key of a private key")
    command.add_argument("--key", type=Path, required=True)
    command.set_defaults(run=lambda args: print(public_key(args.key)))

    command = commands.add_parser("create", help="write an unsigned manifest")
    command.add_argument("--out", type=Path, required=True)
    command.add_argument("--sequence", type=int, required=True, help="must grow with every published manifest")
    command.add_argument("--days", type=int, default=90, help="how long the manifest stays valid")
    command.add_argument("--version", required=True)
    command.add_argument("--minimum-version", required=True, help="older versions are told they must update")
    command.add_argument("--page", required=True, help="https release page")
    command.add_argument("--notes-vi", default="")
    command.add_argument("--notes-en", default="")
    command.add_argument("--file", action="append", default=[], metavar="KIND:ARCH:PATH:URL",
                         help="KIND is appimage, deb, rpm, windows (the installer) or macos (the .app zip); ARCH is x86_64 or aarch64")
    command.add_argument("--disable", action="append", default=[], metavar="ENDPOINT",
                         help="API path the app must stop calling; a trailing * matches a prefix")
    command.set_defaults(run=create)

    command = commands.add_parser("sign", help="write MANIFEST.sig and check it")
    command.add_argument("--key", type=Path, required=True)
    command.add_argument("--manifest", type=Path, required=True)
    command.set_defaults(run=sign)

    args = parser.parse_args()
    args.run(args)


if __name__ == "__main__":
    main()
