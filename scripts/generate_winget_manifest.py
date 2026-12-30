#!/usr/bin/env python3
"""Generate Winget v1.9.0 manifests for Noza from a Windows NSIS installer."""
from __future__ import annotations

import argparse
import datetime
import hashlib
import re
import zipfile
from pathlib import Path

PACKAGE_ID = "TranManhToan.Noza"
REPO_URL = "https://github.com/tranmanhtoan/noza"
SCHEMA_VERSION = "1.9.0"


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest().upper()


def render_manifests(version: str, installer_url: str, sha256: str, release_date: str) -> dict[str, str]:
    sha256 = sha256.strip().upper()
    if not re.fullmatch(r"[0-9A-F]{64}", sha256):
        raise ValueError(f"Invalid SHA-256 hash: {sha256}")

    version_yaml = f"""# yaml-language-server: $schema=https://aka.ms/winget-manifest.version.{SCHEMA_VERSION}.schema.json
PackageIdentifier: {PACKAGE_ID}
PackageVersion: {version}
DefaultLocale: en-US
ManifestType: version
ManifestVersion: {SCHEMA_VERSION}
"""

    installer_yaml = f"""# yaml-language-server: $schema=https://aka.ms/winget-manifest.installer.{SCHEMA_VERSION}.schema.json
PackageIdentifier: {PACKAGE_ID}
PackageVersion: {version}
InstallerLocale: en-US
Platform:
  - Windows.Desktop
MinimumOSVersion: 10.0.19041.0
InstallerType: nullsoft
Scope: user
InstallModes:
  - interactive
  - silent
UpgradeBehavior: install
ReleaseDate: {release_date}
AppsAndFeaturesEntries:
  - DisplayName: Noza
    Publisher: Noza
    DisplayVersion: {version}
    InstallerType: nullsoft
Installers:
  - Architecture: x64
    InstallerUrl: {installer_url}
    InstallerSha256: {sha256}
ManifestType: installer
ManifestVersion: {SCHEMA_VERSION}
"""

    en_locale_yaml = f"""# yaml-language-server: $schema=https://aka.ms/winget-manifest.defaultLocale.{SCHEMA_VERSION}.schema.json
PackageIdentifier: {PACKAGE_ID}
PackageVersion: {version}
PackageLocale: en-US
Publisher: TranManhToan
PublisherUrl: https://github.com/tranmanhtoan
PublisherSupportUrl: {REPO_URL}/issues
PrivacyUrl: {REPO_URL}/blob/main/PRIVACY.md
Author: Tran Manh Toan
PackageName: Noza
PackageUrl: {REPO_URL}
License: MIT
LicenseUrl: {REPO_URL}/blob/main/LICENSE
ShortDescription: Fast, local-first native desktop messenger with AI search and built-in MCP server.
Description: >-
  Noza is a native C++20 and Qt 6 desktop messenger with zero Electron overhead.
  It includes controllable floating pop-ups, a Command Palette (Ctrl+K), local
  hybrid semantic search (SQLite FTS5 + vector), and a built-in localhost MCP
  server with Human-in-the-Loop send approval.
Moniker: noza
Tags:
  - ai
  - chat
  - desktop
  - local-first
  - mcp
  - messenger
  - qt
  - zalo
ReleaseNotesUrl: {REPO_URL}/releases/tag/v{version}
ManifestType: defaultLocale
ManifestVersion: {SCHEMA_VERSION}
"""

    vi_locale_yaml = f"""# yaml-language-server: $schema=https://aka.ms/winget-manifest.locale.{SCHEMA_VERSION}.schema.json
PackageIdentifier: {PACKAGE_ID}
PackageVersion: {version}
PackageLocale: vi-VN
Publisher: TranManhToan
PublisherUrl: https://github.com/tranmanhtoan
PublisherSupportUrl: {REPO_URL}/issues
PrivacyUrl: {REPO_URL}/blob/main/PRIVACY.md
Author: Tran Manh Toan
PackageName: Noza
PackageUrl: {REPO_URL}
License: MIT
LicenseUrl: {REPO_URL}/blob/main/LICENSE
ShortDescription: Ứng dụng nhắn tin desktop gốc nhẹ, lưu cục bộ, có tìm kiếm AI và MCP Server tích hợp.
ReleaseNotesUrl: {REPO_URL}/releases/tag/v{version}
ManifestType: locale
ManifestVersion: {SCHEMA_VERSION}
"""

    return {
        f"{PACKAGE_ID}.yaml": version_yaml,
        f"{PACKAGE_ID}.installer.yaml": installer_yaml,
        f"{PACKAGE_ID}.locale.en-US.yaml": en_locale_yaml,
        f"{PACKAGE_ID}.locale.vi-VN.yaml": vi_locale_yaml,
    }


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--version", required=True, help="Release version (e.g. 1.0.0 or v1.0.0)")
    parser.add_argument("--installer-file", type=Path, help="Path to *-setup.exe to compute SHA-256")
    parser.add_argument("--sha256", help="Explicit SHA-256 hex digest (if --installer-file is not provided)")
    parser.add_argument("--installer-url", help="Override download URL for the installer")
    parser.add_argument(
        "--release-date",
        default=datetime.date.today().isoformat(),
        help="Release date in YYYY-MM-DD format (default: today)",
    )
    parser.add_argument(
        "--out",
        type=Path,
        default=Path("dist-winget"),
        help="Output root directory (creates manifests/t/TranManhToan/Noza/<version>/)",
    )
    parser.add_argument("--zip-out", type=Path, help="Optional path to write a zip archive of the manifests")
    args = parser.parse_args()

    version = args.version.lstrip("v")
    if args.installer_file:
        sha256 = sha256_file(args.installer_file)
        installer_name = args.installer_file.name
    elif args.sha256:
        sha256 = args.sha256
        installer_name = f"Noza-{version}-windows-x86_64-setup.exe"
    else:
        parser.error("Either --installer-file or --sha256 is required")

    installer_url = args.installer_url or f"{REPO_URL}/releases/download/v{version}/{installer_name}"
    sha256 = sha256.strip().upper()
    manifests = render_manifests(version, installer_url, sha256, args.release_date)

    rel_dir = Path("manifests") / PACKAGE_ID[0].lower() / "TranManhToan" / "Noza" / version
    target_dir = args.out / rel_dir
    target_dir.mkdir(parents=True, exist_ok=True)
    for filename, content in manifests.items():
        with (target_dir / filename).open("w", encoding="utf-8", newline="\n") as f:
            f.write(content)

    if args.zip_out:
        args.zip_out.parent.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(args.zip_out, "w", zipfile.ZIP_DEFLATED) as zf:
            for filename in sorted(manifests):
                zf.write(target_dir / filename, rel_dir / filename)

    print(f"Generated Winget manifests in {target_dir}")
    print(f"  InstallerUrl:    {installer_url}")
    print(f"  InstallerSha256: {sha256}")


if __name__ == "__main__":
    main()
