#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="${ROOT}/build-mac"
DIST_DIR="${ROOT}/dist"
APP_NAME="Kora"
APP_VERSION="$(sed -n 's/^project(kora VERSION \([0-9.]*\).*/\1/p' "${ROOT}/CMakeLists.txt" | head -n 1)"
APP_VERSION="${APP_VERSION:-1.0.1}"
APP_BUNDLE="${DIST_DIR}/${APP_NAME}.app"
DMG_PATH="${DIST_DIR}/${APP_NAME}-${APP_VERSION}-macos-arm64.dmg"

QT_PREFIX="${QT_PREFIX:-$(brew --prefix qt)}"
OPENSSL_PREFIX="${OPENSSL_PREFIX:-$(brew --prefix openssl@3)}"

CMAKE_EXTRA_ARGS=()
if [[ -n "${ZALOS_UPDATE_PUBLIC_KEY:-}" || -n "${ZALOS_UPDATE_MANIFEST_URL:-}" ]]; then
  CMAKE_EXTRA_ARGS+=(
    "-DZALOS_UPDATE_PUBLIC_KEY=${ZALOS_UPDATE_PUBLIC_KEY:-}"
    "-DZALOS_UPDATE_MANIFEST_URL=${ZALOS_UPDATE_MANIFEST_URL:-}"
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

rm -rf "${APP_BUNDLE}" "${DMG_PATH}"
mkdir -p "${APP_BUNDLE}/Contents/MacOS" \
         "${APP_BUNDLE}/Contents/Resources/fonts" \
         "${APP_BUNDLE}/Contents/Resources/ocr"

cp "${BUILD_DIR}/kora" "${APP_BUNDLE}/Contents/MacOS/${APP_NAME}"
strip -x "${APP_BUNDLE}/Contents/MacOS/${APP_NAME}" || true
cp "${ROOT}/assets/icons/kora.icns" "${APP_BUNDLE}/Contents/Resources/kora.icns"
cp "${ROOT}/assets/fonts/"* "${APP_BUNDLE}/Contents/Resources/fonts/" || true
cp "${ROOT}/assets/ocr/"* "${APP_BUNDLE}/Contents/Resources/ocr/" || true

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
  <string>kora</string>
  <key>CFBundleIdentifier</key>
  <string>dev.trantoan.kora</string>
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
if [[ "${KORA_SKIP_MACDEPLOYQT:-0}" != "1" ]] && command -v "${QT_PREFIX}/bin/macdeployqt" >/dev/null 2>&1; then
  "${QT_PREFIX}/bin/macdeployqt" "${APP_BUNDLE}" -always-overwrite || true
  # Copy QML-only Qt frameworks not directly linked by the executable (preserve framework symlinks with cp -R)
  for extra_fw in QtQuickLayouts.framework QtQuickShapes.framework QtQuickEffects.framework; do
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
  cat > "${APP_BUNDLE}/Contents/Resources/qt.conf" <<'QTC'
[Paths]
Plugins = ../PlugIns
Imports = ../Resources/qml
QmlImports = ../Resources/qml
Qml2Imports = ../Resources/qml
QTC
fi

# Always re-sign all QML dylibs + bundle AFTER strip, macdeployqt, and install_name_tool (required on Apple Silicon)
SIGN_IDENTITY="${KORA_CODESIGN_IDENTITY:--}"
find "${APP_BUNDLE}/Contents/Resources" -name "*.dylib" -exec codesign --force --sign "${SIGN_IDENTITY}" {} + 2>/dev/null || true
codesign --force --deep --sign "${SIGN_IDENTITY}" "${APP_BUNDLE}"

# Create drag-and-drop .dmg installer unless skipped
if [[ "${KORA_SKIP_DMG:-0}" != "1" ]] && command -v hdiutil >/dev/null 2>&1; then
  DMG_STAGE="$(mktemp -d /tmp/kora-dmg.XXXXXX)"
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
if [[ -f "${DMG_PATH}" ]]; then
  echo "Packaged DMG: ${DMG_PATH}"
  du -sh "${DMG_PATH}"
fi
