#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="${ROOT}/build-mac"
DIST_DIR="${ROOT}/dist"
APP_NAME="Noza"
APP_VERSION="$(sed -n 's/^project(noza VERSION \([0-9.]*\).*/\1/p' "${ROOT}/CMakeLists.txt" | head -n 1)"
APP_VERSION="${APP_VERSION:-1.0.1}"
APP_BUNDLE="${DIST_DIR}/${APP_NAME}.app"
DMG_PATH="${DIST_DIR}/${APP_NAME}-${APP_VERSION}-macos-arm64.dmg"
ZIP_PATH="${DIST_DIR}/${APP_NAME}-${APP_VERSION}-macos-arm64.zip"

QT_PREFIX="${QT_PREFIX:-$(brew --prefix qt)}"
OPENSSL_PREFIX="${OPENSSL_PREFIX:-$(brew --prefix openssl@3)}"

CMAKE_EXTRA_ARGS=()
if [[ -n "${NOZA_UPDATE_PUBLIC_KEY:-}" || -n "${NOZA_UPDATE_MANIFEST_URL:-}" ]]; then
  CMAKE_EXTRA_ARGS+=(
    "-DNOZA_UPDATE_PUBLIC_KEY=${NOZA_UPDATE_PUBLIC_KEY:-}"
    "-DNOZA_UPDATE_MANIFEST_URL=${NOZA_UPDATE_MANIFEST_URL:-}"
  )
fi

cmake -S "${ROOT}" -B "${BUILD_DIR}" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_TESTING=OFF \
  -DZALOS_WITH_CALLS=OFF \
  -DZALOS_USE_MIMALLOC=OFF \
  -DCMAKE_PREFIX_PATH="${QT_PREFIX};${OPENSSL_PREFIX}" \
  ${CMAKE_EXTRA_ARGS[@]+"${CMAKE_EXTRA_ARGS[@]}"}

cmake --build "${BUILD_DIR}" -j"$(sysctl -n hw.ncpu)"

rm -rf "${APP_BUNDLE}" "${DMG_PATH}" "${ZIP_PATH}"
mkdir -p "${APP_BUNDLE}/Contents/MacOS" \
         "${APP_BUNDLE}/Contents/Frameworks" \
         "${APP_BUNDLE}/Contents/Helpers" \
         "${APP_BUNDLE}/Contents/Resources/fonts" \
         "${APP_BUNDLE}/Contents/Resources/ocr" \
         "${APP_BUNDLE}/Contents/Resources/bridges"

cp "${BUILD_DIR}/noza" "${APP_BUNDLE}/Contents/MacOS/${APP_NAME}"
strip -x "${APP_BUNDLE}/Contents/MacOS/${APP_NAME}" || true
cp "${ROOT}/assets/icons/noza.icns" "${APP_BUNDLE}/Contents/Resources/noza.icns"
cp "${ROOT}/assets/fonts/"* "${APP_BUNDLE}/Contents/Resources/fonts/" || true
cp "${ROOT}/assets/ocr/"* "${APP_BUNDLE}/Contents/Resources/ocr/" || true

# Bundle Telegram TDLib (libtdjson.dylib + its Homebrew OpenSSL deps) if installed
TDLIB_DYLIB="$(brew --prefix tdlib 2>/dev/null || true)/lib/libtdjson.dylib"
if [[ -f "${TDLIB_DYLIB}" ]]; then
  cp -L "${TDLIB_DYLIB}" "${APP_BUNDLE}/Contents/Frameworks/libtdjson.dylib"
  chmod 755 "${APP_BUNDLE}/Contents/Frameworks/libtdjson.dylib"
  for dep in $(otool -L "${APP_BUNDLE}/Contents/Frameworks/libtdjson.dylib" | tail -n +2 | awk '{print $1}' | grep -E '^/(opt/homebrew|usr/local)/' || true); do
    dep_base="$(basename "${dep}")"
    if [[ "${dep_base}" != "libtdjson."* && -f "${dep}" && ! -f "${APP_BUNDLE}/Contents/Frameworks/${dep_base}" ]]; then
      cp -L "${dep}" "${APP_BUNDLE}/Contents/Frameworks/${dep_base}"
      chmod 755 "${APP_BUNDLE}/Contents/Frameworks/${dep_base}"
    fi
  done
fi

# Build & bundle WhatsApp Go whatsmeow sidecar (noza-whatsapp-bridge)
if [[ -f "${ROOT}/bridges/whatsapp/main.go" ]]; then
  if command -v go >/dev/null 2>&1; then
    (cd "${ROOT}/bridges/whatsapp" && CGO_ENABLED=0 go build -trimpath -ldflags="-s -w" -o noza-whatsapp-bridge .)
  fi
  if [[ -x "${ROOT}/bridges/whatsapp/noza-whatsapp-bridge" ]]; then
    cp "${ROOT}/bridges/whatsapp/noza-whatsapp-bridge" "${APP_BUNDLE}/Contents/Helpers/noza-whatsapp-bridge"
    chmod 755 "${APP_BUNDLE}/Contents/Helpers/noza-whatsapp-bridge"
  fi
fi

# Bundle LINE sidecar (noza-line-bridge + @evex-dev/linejs runtime)
if [[ -f "${ROOT}/bridges/line/bridge.mjs" && -x "${ROOT}/bridges/line/noza-line-bridge" ]]; then
  cp "${ROOT}/bridges/line/noza-line-bridge" "${APP_BUNDLE}/Contents/Helpers/noza-line-bridge"
  chmod 755 "${APP_BUNDLE}/Contents/Helpers/noza-line-bridge"
  mkdir -p "${APP_BUNDLE}/Contents/Resources/bridges/line"
  cp "${ROOT}/bridges/line/bridge.mjs" "${ROOT}/bridges/line/package.json" "${APP_BUNDLE}/Contents/Resources/bridges/line/"
  if [[ -d "${ROOT}/bridges/line/node_modules" ]]; then
    cp -R "${ROOT}/bridges/line/node_modules" "${APP_BUNDLE}/Contents/Resources/bridges/line/"
  fi
fi

cat > "${APP_BUNDLE}/Contents/Info.plist" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleDevelopmentRegion</key>
  <string>vi</string>
  <key>CFBundleExecutable</key>
  <string>${APP_NAME}</string>
  <key>CFBundleIconFile</key>
  <string>noza</string>
  <key>CFBundleIdentifier</key>
  <string>dev.trantoan.noza</string>
  <key>CFBundleInfoDictionaryVersion</key>
  <string>6.0</string>
  <key>CFBundleName</key>
  <string>${APP_NAME}</string>
  <key>CFBundleDisplayName</key>
  <string>${APP_NAME}</string>
  <key>CFBundlePackageType</key>
  <string>APPL</string>
  <key>CFBundleShortVersionString</key>
  <string>${APP_VERSION}</string>
  <key>CFBundleVersion</key>
  <string>${APP_VERSION}</string>
  <key>LSMinimumSystemVersion</key>
  <string>13.0</string>
  <key>NSHighResolutionCapable</key>
  <true/>
  <key>NSPrincipalClass</key>
  <string>NSApplication</string>
</dict>
</plist>
EOF

# Bundle Qt frameworks & Homebrew dylibs for self-contained distribution
if [[ "${NOZA_SKIP_MACDEPLOYQT:-0}" != "1" ]] && command -v "${QT_PREFIX}/bin/macdeployqt" >/dev/null 2>&1; then
  "${QT_PREFIX}/bin/macdeployqt" "${APP_BUNDLE}" -always-overwrite || true
  # Copy QML-only Qt frameworks not directly linked by the executable (preserve framework symlinks with cp -R)
  for extra_fw in QtQuickLayouts.framework QtQuickShapes.framework QtQuickEffects.framework QtMultimediaQuick.framework; do
    if [[ -d "${QT_PREFIX}/lib/${extra_fw}" && ! -d "${APP_BUNDLE}/Contents/Frameworks/${extra_fw}" ]]; then
      cp -R "$(readlink -f "${QT_PREFIX}/lib/${extra_fw}" 2>/dev/null || echo "${QT_PREFIX}/lib/${extra_fw}")" "${APP_BUNDLE}/Contents/Frameworks/${extra_fw}"
    fi
  done
  # Copy only required QML runtime modules with dereferenced symlinks (-RL)
  QT_QML_SRC="${QT_PREFIX}/share/qt/qml"
  QT_QML_DST="${APP_BUNDLE}/Contents/Resources/qml"
  if [[ -d "${QT_QML_SRC}" ]]; then
    mkdir -p "${QT_QML_DST}"
    for mod in QtQml QtQuick QtMultimedia QtCore; do
      if [[ -e "${QT_QML_SRC}/${mod}" ]]; then
        cp -RL "${QT_QML_SRC}/${mod}" "${QT_QML_DST}/"
      fi
    done
  fi
  # Rewrite Qt framework & Homebrew dylib references across executable, PlugIns, Frameworks, and QML plugins
  python3 - "${APP_BUNDLE}" "${APP_NAME}" <<'PY'
import os, subprocess, sys
app, app_name = sys.argv[1], sys.argv[2]
fw_dir = os.path.join(app, "Contents/Frameworks")
bundled = set(os.listdir(fw_dir)) if os.path.isdir(fw_dir) else set()

def rewrite_target(dep):
    if ".framework/" in dep and (dep.startswith("@rpath/") or "/opt/homebrew/" in dep or "/usr/local/" in dep):
        fw_name = [seg for seg in dep.split("/") if seg.endswith(".framework")][0]
        if fw_name in bundled:
            name = fw_name[:-len(".framework")]
            return f"@executable_path/../Frameworks/{fw_name}/Versions/A/{name}"
    elif dep.endswith(".dylib") and (dep.startswith("@rpath/") or "/opt/homebrew/" in dep or "/usr/local/" in dep):
        base_lib = os.path.basename(dep)
        if base_lib in bundled:
            return f"@executable_path/../Frameworks/{base_lib}"
    return None

for sub in ("Contents/MacOS", "Contents/PlugIns", "Contents/Frameworks", "Contents/Resources/qml"):
    base = os.path.join(app, sub)
    if not os.path.isdir(base):
        continue
    for root, _, files in os.walk(base):
        for fn in files:
            p = os.path.join(root, fn)
            if os.path.islink(p):
                continue
            is_main_exe = (sub == "Contents/MacOS" and fn == app_name)
            is_fw_bin = ("Versions/A/" in p and fn == os.path.basename(os.path.dirname(os.path.dirname(os.path.dirname(p)))).replace(".framework", ""))
            if not (is_main_exe or fn.endswith(".dylib") or is_fw_bin):
                continue
            try:
                out = subprocess.check_output(["otool", "-L", p], text=True, stderr=subprocess.DEVNULL)
            except Exception:
                continue
            lines = out.splitlines()[1:]
            # Fix LC_ID_DYLIB only when otool -D reports an actual install name ID
            own_id = None
            if not is_main_exe:
                try:
                    d_lines = [l.strip() for l in subprocess.check_output(["otool", "-D", p], text=True, stderr=subprocess.DEVNULL).splitlines()[1:] if l.strip()]
                    if d_lines:
                        own_id = d_lines[0]
                        new_id = rewrite_target(own_id)
                        if new_id and own_id != new_id:
                            os.chmod(p, 0o755)
                            subprocess.run(["install_name_tool", "-id", new_id, p], check=False, stderr=subprocess.DEVNULL)
                except Exception:
                    pass
            for line in lines:
                dep = line.strip().split(" ", 1)[0]
                if own_id and dep == own_id:
                    continue
                new_dep = rewrite_target(dep)
                if new_dep and dep != new_dep:
                    os.chmod(p, 0o755)
                    subprocess.run(["install_name_tool", "-change", dep, new_dep, p], check=False, stderr=subprocess.DEVNULL)
            # Strip Homebrew/local LC_RPATH entries from main executable so dyld never loads duplicate Qt
            if is_main_exe:
                try:
                    l_out = subprocess.check_output(["otool", "-l", p], text=True, stderr=subprocess.DEVNULL)
                except Exception:
                    l_out = ""
                rpath_next = False
                for line in l_out.splitlines():
                    s = line.strip()
                    if s == "cmd LC_RPATH":
                        rpath_next = True
                    elif rpath_next and s.startswith("path "):
                        rpath = s[len("path "):].split(" (offset", 1)[0]
                        rpath_next = False
                        if "/opt/homebrew/" in rpath or "/usr/local/" in rpath:
                            os.chmod(p, 0o755)
                            subprocess.run(["install_name_tool", "-delete_rpath", rpath, p], check=False, stderr=subprocess.DEVNULL)
PY
  # Verify required QML runtime plugins and their transitive bundled frameworks have zero unresolved deps
  python3 - "${APP_BUNDLE}" <<'PY'
import glob, os, subprocess, sys
app = sys.argv[1]
fw_dir = os.path.join(app, "Contents/Frameworks")
required_globs = [
    "Contents/Resources/qml/QtMultimedia/*.dylib",
    "Contents/Resources/qml/QtQuick/Templates/*.dylib",
    "Contents/Resources/qml/QtQuick/Layouts/*.dylib",
    "Contents/Resources/qml/QtQuick/Shapes/*.dylib",
    "Contents/Resources/qml/QtQuick/Effects/*.dylib",
    "Contents/Resources/qml/QtQuick/Window/*.dylib",
]
errors = []
queue = []
seen = set()
for pattern in required_globs:
    matches = glob.glob(os.path.join(app, pattern))
    if not matches:
        errors.append(f"Missing required QML plugin matching {pattern}")
        continue
    queue.extend(matches)

while queue:
    binary = os.path.realpath(queue.pop(0))
    if binary in seen:
        continue
    seen.add(binary)
    out = subprocess.check_output(["otool", "-L", binary], text=True)
    for line in out.splitlines()[1:]:
        dep = line.strip().split(" ", 1)[0]
        if dep.startswith("/System/") or dep.startswith("/usr/lib/"):
            continue
        if dep.startswith("@executable_path/../Frameworks/"):
            rel = dep[len("@executable_path/../Frameworks/"):]
            target = os.path.join(fw_dir, rel)
            if not os.path.exists(target):
                errors.append(f"{os.path.relpath(binary, app)} -> missing {dep}")
            else:
                queue.append(target)
        elif dep.startswith("@rpath/") or "/opt/homebrew/" in dep or "/usr/local/" in dep:
            errors.append(f"{os.path.relpath(binary, app)} -> unresolved {dep}")
if errors:
    sys.exit("Bundled QML dependency verification failed:\n" + "\n".join(errors))
PY
  cat > "${APP_BUNDLE}/Contents/Resources/qt.conf" <<'QTC'
[Paths]
Plugins = ../PlugIns
Imports = ../Resources/qml
QmlImports = ../Resources/qml
Qml2Imports = ../Resources/qml
QTC
fi

# Always re-sign all QML dylibs, helper binaries + bundle AFTER strip, macdeployqt, and install_name_tool (required on Apple Silicon)
SIGN_IDENTITY="${NOZA_CODESIGN_IDENTITY:--}"
find "${APP_BUNDLE}/Contents/Resources" -name "*.dylib" -exec codesign --force --sign "${SIGN_IDENTITY}" {} + 2>/dev/null || true
if [[ -x "${APP_BUNDLE}/Contents/Helpers/noza-whatsapp-bridge" ]]; then
  codesign --force --sign "${SIGN_IDENTITY}" "${APP_BUNDLE}/Contents/Helpers/noza-whatsapp-bridge"
fi
codesign --force --deep --sign "${SIGN_IDENTITY}" "${APP_BUNDLE}"

# Create macOS .zip archive for in-app auto-updates unless skipped
if [[ "${NOZA_SKIP_ZIP:-0}" != "1" ]] && command -v ditto >/dev/null 2>&1; then
  ditto -c -k --sequesterRsrc --keepParent "${APP_BUNDLE}" "${ZIP_PATH}"
fi

# Create drag-and-drop .dmg installer unless skipped
if [[ "${NOZA_SKIP_DMG:-0}" != "1" ]] && command -v hdiutil >/dev/null 2>&1; then
  DMG_STAGE="$(mktemp -d /tmp/noza-dmg.XXXXXX)"
  cp -R "${APP_BUNDLE}" "${DMG_STAGE}/"
  ln -s /Applications "${DMG_STAGE}/Applications"
  hdiutil create -volname "${APP_NAME}" \
    -srcfolder "${DMG_STAGE}" \
    -ov -format UDZO \
    "${DMG_PATH}"
  rm -rf "${DMG_STAGE}"
fi

echo "Built: ${APP_BUNDLE}"
du -sh "${APP_BUNDLE}"
if [[ -f "${ZIP_PATH}" ]]; then
  echo "Packaged ZIP: ${ZIP_PATH}"
  du -sh "${ZIP_PATH}"
fi
if [[ -f "${DMG_PATH}" ]]; then
  echo "Packaged DMG: ${DMG_PATH}"
  du -sh "${DMG_PATH}"
fi
