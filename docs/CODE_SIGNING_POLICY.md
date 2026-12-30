# Code Signing Policy

> **Current Status:** Official Windows release binaries are currently **unsigned**. Every release is built transparently in GitHub Actions directly from public git tags and published alongside `SHA256SUMS.txt` checksums. Our release workflow is pre-configured for [SignPath.io](https://about.signpath.io/) / [SignPath Foundation](https://signpath.org/) code signing once Noza meets the Foundation's public adoption and visibility threshold.

## Scope of Release Artifacts (Planned for Signing)

Official Windows release builds produced by [`.github/workflows/release.yml`](../.github/workflows/release.yml) sign the following project-owned executables:

- `noza.exe` — Main Noza desktop application binary
- `bridges/noza-whatsapp-bridge.exe` — Bundled Go (`whatsmeow`) WhatsApp sidecar
- `bridges/noza-line-bridge.exe` — Bundled LINE sidecar
- `Noza-<version>-windows-x86_64-setup.exe` — Per-user NSIS Windows installer

Third-party runtime DLLs (Qt 6, OpenSSL, ONNX Runtime, PDFium, TDLib, WebView2Loader, MSYS2/MinGW runtime libraries) retain their upstream provenance and licenses as documented in [`THIRD_PARTY_NOTICES.md`](../THIRD_PARTY_NOTICES.md).

## Build Provenance & Security

- **CI-only builds:** All signed binaries are compiled exclusively inside GitHub Actions (`windows-latest`) directly from tagged public commits in `https://github.com/tranmanhtoan/noza`. Local developer builds are never submitted for release signing.
- **Key isolation:** Private signing keys remain inside SignPath's Hardware Security Module (HSM) and are never exported or accessible to project maintainers.
- **Signature verification:** Every signed release artifact is verified with `Get-AuthenticodeSignature` in CI before publishing to GitHub Releases and generating `SHA256SUMS.txt`.

## Team Roles & Governance

- **Committers & Reviewers:** `@tranmanhtoan` (project maintainer).
- **Approvers:** `@tranmanhtoan` — release signing requests require explicit approval in the SignPath dashboard (protected with 2FA on both GitHub and SignPath).

## Privacy Policy

This program will not transfer any information to other networked systems unless specifically requested by the user or the person installing or operating it.

Noza does **not** send telemetry, analytics, or crash reports to any server without user action. All external connections (messaging accounts, optional AI/embedding endpoints, optional E2E cloud backups) are strictly opt-in and detailed in [`PRIVACY.md`](../PRIVACY.md).

## SignPath Portal Setup Reference (Maintainers)

When onboarding Noza into [app.signpath.io](https://app.signpath.io/):

1. **Trusted Build System:** Connect the GitHub.com Trusted Build System and install the SignPath GitHub App on `tranmanhtoan/noza`.
2. **Project:** Create a project with slug `noza` (or set repository variable `SIGNPATH_PROJECT_SLUG`).
3. **Signing Policy:** Create `release-signing` linked to the SignPath Foundation certificate, restricted to tagged builds from `.github/workflows/release.yml` (or set `SIGNPATH_SIGNING_POLICY_SLUG`).
4. **Artifact Configurations:** Create two artifact configurations:

### Artifact Configuration 1: `windows-binaries`
```xml
<?xml version="1.0" encoding="utf-8"?>
<artifact-configuration xmlns="http://signpath.io/artifact-configuration/v1">
  <zip-file>
    <pe-file path="**/*.exe" />
  </zip-file>
</artifact-configuration>
```
*(The workflow explicitly copies only project-owned executables — `noza.exe`, and `bridges/noza-whatsapp-bridge.exe` / `bridges/noza-line-bridge.exe` when staged — into the `windows-unsigned-binaries` archive.)*

### Artifact Configuration 2: `windows-installer`
```xml
<?xml version="1.0" encoding="utf-8"?>
<artifact-configuration xmlns="http://signpath.io/artifact-configuration/v1">
  <zip-file>
    <pe-file path="Noza-*-windows-x86_64-setup.exe" />
  </zip-file>
</artifact-configuration>
```

5. **GitHub Repository Settings (`Settings → Secrets and variables → Actions`):**
   - **Secret:** `SIGNPATH_API_TOKEN` — API token of the SignPath CI submitter user.
   - **Variable:** `SIGNPATH_ORGANIZATION_ID` — SignPath Organization GUID.
   - *(Optional Variables if using custom slugs)*: `SIGNPATH_PROJECT_SLUG`, `SIGNPATH_SIGNING_POLICY_SLUG`, `SIGNPATH_BINARIES_ARTIFACT_CONFIG`, `SIGNPATH_INSTALLER_ARTIFACT_CONFIG`.
