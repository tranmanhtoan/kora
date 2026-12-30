# Updates

The app can check a signed manifest, download a newer package and install it. The same manifest can tell installed apps
to stop calling a Zalo endpoint that broke. Both are off in a build that has no key and no manifest address.

## For the owner

### Create the key

    python3 scripts/update_manifest.py keygen --encrypt --out ~/keys/noza-update.pem

The command prints the public key. It needs Python 3.9 or newer and OpenSSL 3 on the path.

Keep the private key outside the repository, on your own machine, with the passphrase in a password manager, and keep
one offline copy. Never put it in CI, in a GitHub secret or in a chat. Protect the GitHub account that hosts the
releases with two-factor sign-in: installed apps trust what that address serves and what the key signs.

### Build variables

Set both, or neither:

| Variable | Value |
| :--- | :--- |
| `NOZA_UPDATE_PUBLIC_KEY` | The line that `keygen` or `public --key <file>` printed |
| `NOZA_UPDATE_MANIFEST_URL` | An https address that stays the same for every release |
| `NOZA_UPDATE_MIN_VERSION` | Optional minimum supported version (set equal to new version to force update) |

For releases built by GitHub Actions, add them as repository **variables** (not secrets). A local build takes them from
the environment or from `-D` options. A GitHub address that stays the same is
`https://github.com/<owner>/<repo>/releases/latest/download/manifest.json`. An address that is not https turns updates
off without an error.

### Publish a release

1. Push the version tag. CI builds the packages, the Windows installer and zip, and creates a draft release with them
   and `SHA256SUMS`.
2. Download the packages and check them with `sha256sum -c SHA256SUMS`.
3. Create the manifest. Give one `--file` for each package, as `kind:arch:local-path:download-address`, where kind is
   `appimage`, `deb`, `rpm`, `windows` (the `-setup.exe`, never the zip) or `macos` (the `.app` zip) and arch is `x86_64` or `aarch64`:

       python3 scripts/update_manifest.py create --out manifest.json --sequence 12 --days 90 \
           --version 1.8.0 --minimum-version 1.7.1 \
           --page https://github.com/<owner>/<repo>/releases/tag/v1.8.0 \
           --notes-vi "Sửa lỗi gửi ảnh" --notes-en "Fixes sending pictures" \
           --file appimage:x86_64:./NAME.AppImage:https://github.com/<owner>/<repo>/releases/download/v1.8.0/NAME.AppImage

4. Sign it: `python3 scripts/update_manifest.py sign --key ~/keys/noza-update.pem --manifest manifest.json`
5. Attach `manifest.json` and `manifest.json.sig` to the draft, then publish it.

`--sequence` must be higher than in every manifest you published before. Keep the last one so you know the number.
Versions older than `--minimum-version` are told they must update, and cannot close that notice.

### Sign the Windows files

With an Authenticode certificate, add two repository **secrets**: `WINDOWS_CERTIFICATE` (the `.pfx` file as base64) and
`WINDOWS_CERTIFICATE_PASSWORD`. CI then signs the program, the uninstaller and the installer. Without them the files are
not signed, Windows shows an "unknown publisher" warning, and the build says so. The installer you list in the manifest
must be the file as CI produced it: signing changes its size and hash.

### Renew before it expires

A manifest is valid for `--days` days (90 by default). Before that, create it again with the same packages and a higher
sequence, sign it, and replace both files on the latest release. Otherwise apps report that the update information is
out of date and offer no update. An app that reads one new and one old file while you replace them rejects the pair and
tries again later.

### Switch off an endpoint without a release

Create the manifest for the current version again with a higher sequence and add `--disable`, once per endpoint, for
example `--disable /api/message/sms`. A trailing `*` matches a prefix. Sign and replace both files. To switch the
endpoint on again, publish a manifest without it.

Apps pick the list up at their next check. With checking set to "Off" the list is not refreshed either. The last list
keeps applying after the manifest expires, and after the app is updated until its next check. Sign-in and sign-out
cannot be switched off.

### If the key is lost or leaked

**Lost:** you can no longer publish anything to installed apps, neither updates nor endpoint changes. Make a new key,
release a build that carries it, and ask users to install that build by hand.

**Leaked:** whoever has the key can get code onto users' computers if they can also change what the manifest address
serves. Secure the hosting account first. Make a new key, build a release with it, and publish that release in a
manifest signed with the **old** key, so installed apps move to the new one. From then on sign with the new key only.
Tell users to install by hand if you cannot be sure the address was never changed.

## For developers

The code is in `src/core/network/update_manifest.*` and `update_controller.*`; package handling is in
`src/core/platform/app_updater.*`. The Windows package is described in `packaging/windows/README.md`. `tests/test_update.cpp` runs against a loopback server.

### Format

`manifest.json.sig`, at the manifest address plus `.sig`, is a 64-byte Ed25519 signature over the exact bytes of
`manifest.json`.

| Field | Meaning |
| :--- | :--- |
| `format` | `1` |
| `sequence` | Positive integer that grows with every manifest |
| `expires` | Unix time in seconds |
| `version`, `minimumVersion` | Newest version, and the oldest still supported |
| `page` | Optional https release page |
| `notes` | Optional `vi` and `en` text |
| `files` | `kind`, `arch`, `url`, `size`, `sha256` (lowercase hex) for each package |
| `disabledEndpoints` | API paths, up to 256 |

### Checks

A manifest is refused when it is larger than 64 KiB, its signature or format is wrong, it expired, or its sequence is
lower than the last accepted one (or equal with other content). Expiry uses the later of the system clock and the
server's `Date` header. Addresses must be https, also after a redirect. Requests carry no cookies and nothing about the
account or the computer.

A download must have the signed size and SHA-256 before anything runs it. An AppImage is hashed again after it is
copied beside the running one. On Windows the installer is hashed again when the person chooses to
install; it then waits for the app to exit, replaces the files and opens the app again. For `.deb` and `.rpm`, the file is copied to a directory owned by root and hashed there
before the package manager gets it.

The last accepted manifest is stored with its signature and checked again at start. From it the app remembers a newer
version after a restart, as long as it has not expired (only the system clock is available then), and applies the
endpoint list. Nothing is downloaded at start without a check or a click.

### Failures

A failed check keeps the stored manifest, the endpoint list and any update already known. A download that fails or does
not match is deleted. If installing fails, the verified file is saved to Downloads. A manifest that cannot be written to
disk is not used.

Snap, Flatpak, Nix, the Windows zip and unrecognised installs read the manifest for the endpoint list but never download a package.
