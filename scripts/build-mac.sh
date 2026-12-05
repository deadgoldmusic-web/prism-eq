#!/bin/bash
# Prism EQ — Dead Gold Plugins
# Builds the Universal (Apple Silicon + Intel) AU / VST3 / Standalone, runs the DSP tests,
# code-signs, and produces a double-click macOS installer package (.pkg).
#
#   ./scripts/build-mac.sh            build + test + make installer, then open it
#   ./scripts/build-mac.sh --no-open  same, but don't open the installer at the end
#
# Optional signing for distribution (otherwise an ad-hoc signature is used, fine for your own Mac):
#   DEV_ID_APP="Developer ID Application: Your Name (TEAMID)"
#   DEV_ID_INSTALLER="Developer ID Installer: Your Name (TEAMID)"
#   NOTARY_PROFILE="notarytool-keychain-profile"   (xcrun notarytool store-credentials ...)
set -Eeuo pipefail
trap 'echo "error: build-mac.sh failed at line $LINENO: $BASH_COMMAND (exit $?)" >&2' ERR

cd "$(dirname "$0")/.."
ROOT="$(pwd)"
VERSION="$(sed -n 's/^project(PrismEQ VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)"
BUILD="$ROOT/build-mac"
OUT="$ROOT/dist"
ART="$BUILD/PrismEQ_artefacts/Release"
OPEN_PKG=1
[[ "${1:-}" == "--no-open" ]] && OPEN_PKG=0

step() { printf "\n\033[1;33m==> %s\033[0m\n" "$*"; }
fail() { printf "\n\033[1;31mError: %s\033[0m\n" "$*"; exit 1; }

# ---- prerequisites -------------------------------------------------------------------------
step "Checking tools"
xcode-select -p >/dev/null 2>&1 || {
    echo "Apple's Command Line Tools are required. A window will open to install them;"
    echo "run this script again when that finishes."
    xcode-select --install || true
    exit 1
}
if ! command -v cmake >/dev/null 2>&1; then
    if command -v brew >/dev/null 2>&1; then
        brew install cmake
    else
        fail "CMake is required. Install it from https://cmake.org/download/ (or install Homebrew, then: brew install cmake)"
    fi
fi
echo "cmake $(cmake --version | head -1 | awk '{print $3}'), $(sw_vers -productName) $(sw_vers -productVersion) on $(uname -m)"

# ---- build ------------------------------------------------------------------------------------
step "Configuring (Universal: arm64 + x86_64)"
cmake -S . -B "$BUILD" -DCMAKE_BUILD_TYPE=Release -DPRISM_UNIVERSAL=ON ${PRISM_EXTRA_CMAKE_ARGS:-}

step "Building (this takes a few minutes the first time)"
cmake --build "$BUILD" --config Release --parallel "$(sysctl -n hw.ncpu)" \
      --target PrismEQ_AU PrismEQ_VST3 PrismEQ_Standalone PrismTests

step "Running DSP tests"
"$BUILD/PrismTests_artefacts/Release/PrismTests" || fail "DSP tests failed - not packaging."

# ---- sign ------------------------------------------------------------------------------------
SIGN_ID="${DEV_ID_APP:--}"
step "Code signing (${SIGN_ID/#-/ad-hoc})"
for b in "$ART/AU/Prism EQ.component" "$ART/VST3/Prism EQ.vst3" "$ART/Standalone/Prism EQ.app"; do
    [[ -e "$b" ]] || fail "missing build product: $b"
    if [[ "$SIGN_ID" == "-" ]]; then
        # the linker already ad-hoc signs arm64 binaries; re-signing is best effort
        codesign --force --deep --sign - "$b" || echo "warning: ad-hoc re-sign failed for $b (keeping linker signature)"
    else
        codesign --force --deep --options runtime --timestamp --sign "$SIGN_ID" "$b"
    fi
done

# ---- package -----------------------------------------------------------------------------------
step "Building installer package"
STAGE="$BUILD/pkgstage"
rm -rf "$STAGE" && mkdir -p "$STAGE"/{au,vst3,app} "$OUT"
ditto "$ART/AU/Prism EQ.component" "$STAGE/au/Prism EQ.component"
ditto "$ART/VST3/Prism EQ.vst3"    "$STAGE/vst3/Prism EQ.vst3"
ditto "$ART/Standalone/Prism EQ.app" "$STAGE/app/Prism EQ.app"

# Non-relocatable components: always install to the standard folders, even if an older copy
# of the bundle exists somewhere else on disk.
component_pkg() {  # <stage dir> <id> <install location> <output>
    local plist="$BUILD/$(basename "$4" .pkg).plist"
    pkgbuild --analyze --root "$1" "$plist"
    # mark every bundle entry non-relocatable (Delete+Add works whether or not the key exists)
    local i=0
    while /usr/libexec/PlistBuddy -c "Print :$i" "$plist" >/dev/null 2>&1; do
        /usr/libexec/PlistBuddy -c "Delete :$i:BundleIsRelocatable" "$plist" >/dev/null 2>&1 || true
        /usr/libexec/PlistBuddy -c "Add :$i:BundleIsRelocatable bool false" "$plist"
        i=$((i + 1))
    done
    pkgbuild --root "$1" --component-plist "$plist" --identifier "$2" --version "$VERSION" \
             --install-location "$3" "$4"
}
component_pkg "$STAGE/au"   com.deadgoldplugins.prismeq.au   "/Library/Audio/Plug-Ins/Components" "$BUILD/au.pkg"
component_pkg "$STAGE/vst3" com.deadgoldplugins.prismeq.vst3 "/Library/Audio/Plug-Ins/VST3"       "$BUILD/vst3.pkg"
component_pkg "$STAGE/app"  com.deadgoldplugins.prismeq.app  "/Applications"                      "$BUILD/app.pkg"

sed "s/@VERSION@/$VERSION/g" installer/distribution.xml > "$BUILD/distribution.xml"
PKG="$OUT/Prism EQ $VERSION (macOS).pkg"
if [[ -n "${DEV_ID_INSTALLER:-}" ]]; then
    productbuild --distribution "$BUILD/distribution.xml" --resources installer --package-path "$BUILD" \
                 --sign "$DEV_ID_INSTALLER" "$PKG"
else
    productbuild --distribution "$BUILD/distribution.xml" --resources installer --package-path "$BUILD" "$PKG"
fi

if [[ -n "${NOTARY_PROFILE:-}" && -n "${DEV_ID_INSTALLER:-}" ]]; then
    step "Notarizing"
    xcrun notarytool submit "$PKG" --keychain-profile "$NOTARY_PROFILE" --wait
    xcrun stapler staple "$PKG"
fi

step "Done"
echo "Installer: $PKG"
echo "After installing, rescan plug-ins in your DAW. Logic Pro: the AU appears under Audio Units > Dead Gold Plugins."
[[ $OPEN_PKG -eq 1 ]] && open "$PKG"
exit 0
