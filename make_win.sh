#!/usr/bin/env bash
set -e

mkdir -p build-win

RAYLIB_SRC="deps/raylib/src"
RAYLIB_FILES=(
    "$RAYLIB_SRC/rcore.c"
    "$RAYLIB_SRC/rshapes.c"
    "$RAYLIB_SRC/rtextures.c"
    "$RAYLIB_SRC/rtext.c"
    "$RAYLIB_SRC/rmodels.c"
    "$RAYLIB_SRC/raudio.c"
    "$RAYLIB_SRC/rglfw.c"
)


CLIENT_FILES=(
    "src/client_main.c"
    "src/net.c"
    "src/editor.c"
    "src/render.c"
)

echo "Compiling client.exe for Windows (x86_64-windows-gnu)..."

zig cc -target x86_64-windows-gnu -std=c11 -O2 \
    -DPLATFORM_DESKTOP -DGRAPHICS_API_OPENGL_33 \
    -Isrc \
    -I"$RAYLIB_SRC" \
    -I"$RAYLIB_SRC/external/glfw/include" \
    "${RAYLIB_FILES[@]}" \
    "${CLIENT_FILES[@]}" \
    -lopengl32 -lgdi32 -lwinmm -lws2_32 \
    -o build-win/client.exe

echo "Done! Executable ready at: build-win/client.exe"

