#!/bin/bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")" && pwd)"
BUILD_DIR="$ROOT_DIR/build"
APP_DIR="$BUILD_DIR/PikoIsland.app"
OBJ_DIR="$BUILD_DIR/obj"

MIN_MACOS="12.0"
export MACOSX_DEPLOYMENT_TARGET="$MIN_MACOS"
SDK_PATH="$(xcrun --show-sdk-path)"
HOST_ARCH="$(uname -m)"
read -r -a MACOS_ARCHS <<< "${PIKO_MACOS_ARCHS:-arm64 x86_64}"

if [ "${#MACOS_ARCHS[@]}" -eq 0 ]; then
    echo "Error: MACOS_ARCHS is empty." >&2
    exit 1
fi

rm -rf "$OBJ_DIR" "$APP_DIR"
mkdir -p "$APP_DIR/Contents/MacOS" "$APP_DIR/Contents/Resources"

COMMON_FLAGS=(
    -std=c++17
    -O2
    -Wall
    -Wextra
    -Wunguarded-availability-new
    -Werror=unguarded-availability-new
    -isysroot "$SDK_PATH"
    "-mmacosx-version-min=$MIN_MACOS"
    "-I$ROOT_DIR/src"
)
OBJCXX_EXTRA=(-fobjc-arc)
LINK_FLAGS=(-std=c++17 -O2 -isysroot "$SDK_PATH" "-mmacosx-version-min=$MIN_MACOS")
FRAMEWORKS=(
    -framework Cocoa
    -framework QuartzCore
    -framework CoreGraphics
    -framework CoreText
    -framework Carbon
    -framework Foundation
    -framework Network
    -framework CoreServices
    -framework ApplicationServices
    -framework CoreAudio
    -framework AudioToolbox
    -framework UniformTypeIdentifiers
    -framework UserNotifications
    -framework Security
    -framework CoreFoundation
)

CORE_SRCS=(
    "src/core/config.cpp"
    "src/core/file_share.cpp"
    "src/core/i18n.cpp"
    "src/core/ipc.cpp"
    "src/core/spotlight.cpp"
    "src/core/app.cpp"
    "src/core/ui_draw.cpp"
    "src/core/ui_draw_tabs.cpp"
)

compile_arch_core_and_canvas() {
    local arch="$1"
    local aobj="$OBJ_DIR/$arch"
    mkdir -p "$aobj"
    for src in "${CORE_SRCS[@]}"; do
        local obj="$aobj/$(basename "$src" .cpp).o"
        clang++ -arch "$arch" "${COMMON_FLAGS[@]}" -c "$ROOT_DIR/$src" -o "$obj"
    done
    clang++ -arch "$arch" "${COMMON_FLAGS[@]}" "${OBJCXX_EXTRA[@]}" \
        -c "$ROOT_DIR/src/platform/macos/cg_canvas.mm" -o "$aobj/cg_canvas.o"
}

ARCH_BINS=()
for arch in "${MACOS_ARCHS[@]}"; do
    aobj="$OBJ_DIR/$arch"
    compile_arch_core_and_canvas "$arch"
    clang++ -arch "$arch" "${COMMON_FLAGS[@]}" -c "$ROOT_DIR/src/main.cpp" -o "$aobj/main.o"
    clang++ -arch "$arch" "${COMMON_FLAGS[@]}" "${OBJCXX_EXTRA[@]}" \
        -c "$ROOT_DIR/src/platform/macos/macos_platform.mm" -o "$aobj/macos_platform.o"

    ARCH_CORE_OBJS=()
    for src in "${CORE_SRCS[@]}"; do
        ARCH_CORE_OBJS+=("$aobj/$(basename "$src" .cpp).o")
    done
    bin_out="$BUILD_DIR/piko-island-$arch"
    clang++ -arch "$arch" "${LINK_FLAGS[@]}" "${ARCH_CORE_OBJS[@]}" \
        "$aobj/main.o" "$aobj/cg_canvas.o" "$aobj/macos_platform.o" \
        "${FRAMEWORKS[@]}" -o "$bin_out"
    ARCH_BINS+=("$bin_out")
done

if [ "${#ARCH_BINS[@]}" -gt 1 ]; then
    lipo -create "${ARCH_BINS[@]}" -output "$APP_DIR/Contents/MacOS/piko-island"
else
    cp "${ARCH_BINS[0]}" "$APP_DIR/Contents/MacOS/piko-island"
fi
rm -f "${ARCH_BINS[@]}"
strip -x "$APP_DIR/Contents/MacOS/piko-island"

cp "$ROOT_DIR/resources/Info.plist" "$APP_DIR/Contents/Info.plist"
if [ -f "$ROOT_DIR/resources/AppIcon.icns" ]; then
    cp "$ROOT_DIR/resources/AppIcon.icns" "$APP_DIR/Contents/Resources/AppIcon.icns"
fi
find "$APP_DIR" -name '.DS_Store' -delete
xattr -cr "$APP_DIR"
codesign --force --deep --sign - "$APP_DIR"
codesign --verify --deep --strict --verbose=2 "$APP_DIR"

HOST_OBJ_DIR="$OBJ_DIR/$HOST_ARCH"
if [ ! -d "$HOST_OBJ_DIR" ]; then
    compile_arch_core_and_canvas "$HOST_ARCH"
fi
HOST_CORE_OBJS=()
for src in "${CORE_SRCS[@]}"; do
    HOST_CORE_OBJS+=("$HOST_OBJ_DIR/$(basename "$src" .cpp).o")
done

clang++ -arch "$HOST_ARCH" "${COMMON_FLAGS[@]}" "${HOST_CORE_OBJS[@]}" \
    "$ROOT_DIR/tests/test_core.cpp" -framework Security -framework CoreFoundation -pthread -o "$BUILD_DIR/piko_tests"
clang++ -arch "$HOST_ARCH" "${COMMON_FLAGS[@]}" "${OBJCXX_EXTRA[@]}" \
    "${HOST_CORE_OBJS[@]}" "$HOST_OBJ_DIR/cg_canvas.o" "$ROOT_DIR/tests/render_preview.mm" \
    "${FRAMEWORKS[@]}" -o "$BUILD_DIR/render_preview"

echo "Running unit tests..."
"$BUILD_DIR/piko_tests"
echo "Build successful: $APP_DIR"
