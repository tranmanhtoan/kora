# Winget Packaging for Kora (`TranManhToan.Kora`)

This directory documents how Kora is packaged and published to the Windows Package Manager Community Repository (`microsoft/winget-pkgs`), allowing Windows users to install Kora with:

```powershell
winget install Kora
# Or by exact ID:
winget install TranManhToan.Kora
```

## 1. Automatic Manifest Generation (Every Release)

When a tag `v*` is pushed (e.g. `git tag v1.0.0 && git push origin v1.0.0`), `.github/workflows/release.yml`:

1. Builds `Kora-<version>-windows-x86_64-setup.exe` (NSIS per-user installer).
2. Runs `scripts/generate_winget_manifest.py` to generate valid Winget `1.9.0` manifests (`TranManhToan.Kora.yaml`, `.installer.yaml`, `.locale.en-US.yaml`, `.locale.vi-VN.yaml`) with the real SHA-256 checksum and attaches `Kora-<version>-winget-manifests.zip` to the GitHub Release.
3. If the repository secret **`WINGET_TOKEN`** is configured, automatically runs `vedantmgoyal9/winget-releaser` to open a PR against `microsoft/winget-pkgs`.

## 2. First-Time Submission to `microsoft/winget-pkgs`

`winget-releaser` updates existing packages automatically. For the **very first release** (`v1.0.0`):

1. Fork [microsoft/winget-pkgs](https://github.com/microsoft/winget-pkgs).
2. Download `Kora-1.0.0-winget-manifests.zip` from your GitHub Release (or generate it locally):
   ```powershell
   python scripts/generate_winget_manifest.py --version 1.0.0 --installer-file dist-win/Kora-1.0.0-windows-x86_64-setup.exe --out dist-winget
   ```
3. Validate and test locally on Windows:
   ```powershell
   winget validate --manifest dist-winget\manifests\t\TranManhToan\Kora\1.0.0
   winget settings --enable LocalManifestFiles
   winget install --manifest dist-winget\manifests\t\TranManhToan\Kora\1.0.0
   ```
4. Copy `manifests/t/TranManhToan/Kora/1.0.0/` into your `winget-pkgs` fork and open a Pull Request to `microsoft/winget-pkgs`.

## 3. Enabling Automatic PRs for Future Releases

Once the first PR is merged into `microsoft/winget-pkgs`:

1. Create a GitHub Personal Access Token (classic) with `public_repo` scope.
2. Add it to your Kora repository under **Settings → Secrets and variables → Actions** as `WINGET_TOKEN`.
3. Every future `v*` tag release will automatically open a Winget update PR.
