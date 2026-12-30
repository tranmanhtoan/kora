param(
    [string]$BuildDir = "build-win",
    [string]$OutDir = "dist-win"
)

$ErrorActionPreference = "Stop"

# Run inside MSYS2 UCRT64 shell (or with UCRT64 bin on PATH):
# Go (version in bridges/whatsapp/go.mod), Node.js 24 with npm, and VS x64 runtime required.
# Required packages:
#   mingw-w64-ucrt-x86_64-{gcc,lld,cmake,ninja,pkgconf,openssl,zlib,xz,zstd,libsodium,curl,qt6-base,qt6-declarative,qt6-svg,qt6-multimedia,qt6-multimedia-wmf,qt6-imageformats,qt6-shadertools,nsis,python}

$cmakeArgs = @(
  "-S", ".", "-B", $BuildDir, "-G", "Ninja",
  "-DCMAKE_BUILD_TYPE=Release",
  "-DBUILD_TESTING=OFF",
  "-DZALOS_WITH_CALLS=OFF",
  "-DZALOS_USE_MIMALLOC=OFF",
  "-DCMAKE_EXE_LINKER_FLAGS=-s -fuse-ld=lld"
)
if ($env:ZALOS_UPDATE_PUBLIC_KEY -or $env:ZALOS_UPDATE_MANIFEST_URL) {
  $cmakeArgs += "-DZALOS_UPDATE_PUBLIC_KEY=$($env:ZALOS_UPDATE_PUBLIC_KEY)"
  $cmakeArgs += "-DZALOS_UPDATE_MANIFEST_URL=$($env:ZALOS_UPDATE_MANIFEST_URL)"
}

foreach ($tool in @("go", "npm.cmd", "python", "cmake", "g++", "makensis")) {
  Get-Command $tool -ErrorAction Stop | Out-Null
}
$toolchain = Split-Path -Parent (Split-Path -Parent (Get-Command g++).Source)
if (!(Test-Path "$toolchain/bin/onnxruntime.dll") -or !(Test-Path "$toolchain/bin/pdfium.dll")) {
  python scripts/fetch_windows_libs.py $toolchain
  if ($LASTEXITCODE -ne 0) { throw "Windows runtime download failed" }
}
cmake @cmakeArgs
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed" }

cmake --build $BuildDir -j
if ($LASTEXITCODE -ne 0) { throw "Windows build failed" }

python scripts/package_windows.py --build $BuildDir --out $OutDir
if ($LASTEXITCODE -ne 0) { throw "Packaging or connection checks failed" }
Write-Host "Windows installer & portable zip generated in $OutDir"
