#!/usr/bin/env bash
set -e

mkdir -p build-oldlinux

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

zig cc -target x86_64-linux-gnu.2.28 -std=c11 -O2 \
    -DPLATFORM_DESKTOP -DGRAPHICS_API_OPENGL_33 \
    -D_GLFW_X11 \
    -Isrc \
    -I"$RAYLIB_SRC" \
    -I"$RAYLIB_SRC/external/glfw/include" \
    -I/usr/include \
    -L/usr/lib/x86_64-linux-gnu \
    "${RAYLIB_FILES[@]}" \
    "${CLIENT_FILES[@]}" \
    -lGL -lX11 -lXrandr -lXinerama -lXi -lXcursor -lm -lpthread -ldl \
    -o build-oldlinux/client

echo "Done! Ready at build-oldlinux/client"

