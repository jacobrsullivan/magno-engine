#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Jacob Sullivan
# SPDX-License-Identifier: Apache-2.0
#
# Build prebuilt GDExtension binaries and assemble a self-contained drop-in
# `addons/magnetoforce/` archive under `dist/magnetoforce-addon-v0.2.0.zip`.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SCONS="${SCONS:-$ROOT/.buildenv/bin/scons}"
VERSION="${1:-v0.2.0}"
DIST_DIR="$ROOT/dist"
STAGE_DIR="$DIST_DIR/stage"
ADDON_OUT="$STAGE_DIR/addons/magnetoforce"

echo "[package] Building macOS universal GDExtension (template_debug + template_release)..."
"$SCONS" -C "$ROOT/magnetoforce" platform=macos target=template_debug arch=universal -j8
"$SCONS" -C "$ROOT/magnetoforce" platform=macos target=template_release arch=universal -j8

if xcrun --sdk iphoneos --show-sdk-path >/dev/null 2>&1; then
    echo "[package] iOS SDK detected — building iOS arm64 static .xcframeworks..."
    "$SCONS" -C "$ROOT/magnetoforce" platform=ios target=template_debug arch=arm64 -j8
    "$SCONS" -C "$ROOT/magnetoforce" platform=ios target=template_release arch=arm64 -j8
else
    echo "[package] (iOS SDK not present on this host; packaging existing bin/ contents)"
fi

if command -v emcc >/dev/null 2>&1; then
    echo "[package] Emscripten detected — building WebAssembly wasm32 (threads + nothreads)..."
    "$SCONS" -C "$ROOT/magnetoforce" platform=web target=template_debug arch=wasm32 threads=yes -j8
    "$SCONS" -C "$ROOT/magnetoforce" platform=web target=template_release arch=wasm32 threads=yes -j8
    "$SCONS" -C "$ROOT/magnetoforce" platform=web target=template_debug arch=wasm32 threads=no -j8
    "$SCONS" -C "$ROOT/magnetoforce" platform=web target=template_release arch=wasm32 threads=no -j8
else
    echo "[package] (emcc not on PATH; packaging existing web .wasm binaries if present)"
fi

rm -rf "$STAGE_DIR"
mkdir -p "$ADDON_OUT/bin"

cp -R "$ROOT/game/addons/magnetoforce/bin/"* "$ADDON_OUT/bin/"
cp "$ROOT/game/addons/magnetoforce/magnetoforce.gdextension" "$ADDON_OUT/"
cp "$ROOT/magnetoforce/params/default.params" "$ADDON_OUT/"
cp "$ROOT/magnetoforce/params/hero_cylinder.lut" "$ADDON_OUT/"
cp "$ROOT/LICENSE" "$ROOT/NOTICE" "$ROOT/README.md" "$ADDON_OUT/"

mkdir -p "$DIST_DIR"
ZIP_PATH="$DIST_DIR/magnetoforce-addon-${VERSION}.zip"
rm -f "$ZIP_PATH"
(cd "$STAGE_DIR" && zip -r -q "$ZIP_PATH" addons/)
rm -rf "$STAGE_DIR"

echo "[package] Built prebuilt addon archive: $ZIP_PATH"
unzip -l "$ZIP_PATH"
