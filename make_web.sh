#!/usr/bin/env bash
set -e

source ~/git_cloned/emsdk/emsdk_env.sh
mkdir -p build-web

RAYLIB_SRC="deps/raylib/src"
RAYLIB_FILES=(
    "$RAYLIB_SRC/rcore.c"
    "$RAYLIB_SRC/rshapes.c"
    "$RAYLIB_SRC/rtextures.c"
    "$RAYLIB_SRC/rtext.c"
    "$RAYLIB_SRC/rmodels.c"
    "$RAYLIB_SRC/raudio.c"
)

CLIENT_FILES=(
    "src/client_main.c"
    "src/net.c"
    "src/editor.c"
    "src/render.c"
)

emcc -std=gnu11 -O1 \
    -DPLATFORM_WEB -DGRAPHICS_API_OPENGL_ES2 \
    -Isrc -I"$RAYLIB_SRC" \
    "${RAYLIB_FILES[@]}" \
    "${CLIENT_FILES[@]}" \
    -sUSE_GLFW=3 \
    -sFULL_ES2=1 \
    -sALLOW_MEMORY_GROWTH=1 \
    -lwebsocket.js \
    --shell-file "$RAYLIB_SRC/minshell.html" \
    -o build-web/index.html

echo "Web build ready in build-web/index.html"

