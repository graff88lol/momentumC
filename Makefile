
CC_ZIG = zig cc
CFLAGS_COMMON = -std=gnu11 -O2 -Isrc -Ideps/box2d/include -Ideps/box2d/src

RAYLIB_SRC = deps/raylib/src
RAYLIB_INC = -I$(RAYLIB_SRC) -I$(RAYLIB_SRC)/external/glfw/include
RAYLIB_DESKTOP = \
	$(RAYLIB_SRC)/rcore.c \
	$(RAYLIB_SRC)/rshapes.c \
	$(RAYLIB_SRC)/rtextures.c \
	$(RAYLIB_SRC)/rtext.c \
	$(RAYLIB_SRC)/rmodels.c \
	$(RAYLIB_SRC)/raudio.c \
	$(RAYLIB_SRC)/rglfw.c

RAYLIB_WEB = \
	$(RAYLIB_SRC)/rcore.c \
	$(RAYLIB_SRC)/rshapes.c \
	$(RAYLIB_SRC)/rtextures.c \
	$(RAYLIB_SRC)/rtext.c \
	$(RAYLIB_SRC)/rmodels.c \
	$(RAYLIB_SRC)/raudio.c

BOX2D_SRCS = $(wildcard deps/box2d/src/*.c)
SERVER_SRCS = src/server_main.c src/server_ui.c src/net.c src/sim.c $(BOX2D_SRCS)
CLIENT_SRCS = src/client_main.c src/net.c src/sim.c src/editor.c src/render.c $(BOX2D_SRCS)

.PHONY: all native win oldlinux x86 web clean

all: native

# 1. Текущий Linux (с -mcpu=x86_64, чтобы бинарник без SIGILL запускался и у брата)
native:
	mkdir -p build
	$(CC_ZIG) -mcpu=x86_64 $(CFLAGS_COMMON) $(SERVER_SRCS) -lncursesw -ltinfow -lm -lpthread -o build/server
	$(CC_ZIG) -mcpu=x86_64 $(CFLAGS_COMMON) -DPLATFORM_DESKTOP -DGRAPHICS_API_OPENGL_33 -D_GLFW_X11 \
		$(RAYLIB_INC) $(RAYLIB_DESKTOP) $(CLIENT_SRCS) \
		-lGL -lX11 -lXrandr -lXinerama -lXi -lXcursor -lm -lpthread -ldl -o build/client

# 2. Windows 64-bit (.exe)
win:
	mkdir -p build-win
	$(CC_ZIG) -target x86_64-windows-gnu $(CFLAGS_COMMON) -DPLATFORM_DESKTOP -DGRAPHICS_API_OPENGL_33 \
		$(RAYLIB_INC) $(RAYLIB_DESKTOP) $(CLIENT_SRCS) \
		-lopengl32 -lgdi32 -lwinmm -lws2_32 -o build-win/client.exe

# 3. Старый 64-bit Linux (GLIBC 2.28 + статический сервер на musl)
oldlinux:
	mkdir -p build-oldlinux
	$(CC_ZIG) -target x86_64-linux-musl -static $(CFLAGS_COMMON) $(SERVER_SRCS) -lm -lpthread -o build-oldlinux/server
	$(CC_ZIG) -target x86_64-linux-gnu.2.28 -mcpu=x86_64 $(CFLAGS_COMMON) \
		-DPLATFORM_DESKTOP -DGRAPHICS_API_OPENGL_33 -D_GLFW_X11 \
		$(RAYLIB_INC) -I/usr/include -L/usr/lib/x86_64-linux-gnu \
		$(RAYLIB_DESKTOP) $(CLIENT_SRCS) \
		-lGL -lX11 -lXrandr -lXinerama -lXi -lXcursor -lm -lpthread -ldl -o build-oldlinux/client

# 4. Древний 32-bit Linux без SSE2 (i586 + OpenGL 2.1)
x86:
	mkdir -p build-x86
	$(CC_ZIG) -target x86-linux-musl -march=i586 -mno-sse -mno-sse2 -static $(CFLAGS_COMMON) $(SERVER_SRCS) -lm -lpthread -o build-x86/server
	$(CC_ZIG) -target x86-linux-gnu.2.17 -march=i586 -mno-sse -mno-sse2 $(CFLAGS_COMMON) \
		-DPLATFORM_DESKTOP -DGRAPHICS_API_OPENGL_21 -D_GLFW_X11 \
		$(RAYLIB_INC) -I/usr/include -L/usr/lib/i386-linux-gnu \
		$(RAYLIB_DESKTOP) $(CLIENT_SRCS) \
		-lGL -lX11 -lXrandr -lXinerama -lXi -lXcursor -lm -lpthread -ldl -o build-x86/client

# 5. Браузерная версия (WebAssembly через Emscripten)
web:
	mkdir -p build-web
	bash -c 'source ~/git_cloned/emsdk/emsdk_env.sh && emcc -std=gnu11 -O1 \
		-DBOX2D_DISABLE_SIMD \
		-Isrc -Ideps/box2d/include -Ideps/box2d/src \
		-DPLATFORM_WEB -DGRAPHICS_API_OPENGL_ES2 \
		-I$(RAYLIB_SRC) $(RAYLIB_WEB) $(CLIENT_SRCS) \
		-sUSE_GLFW=3 -sFULL_ES2=1 -sALLOW_MEMORY_GROWTH=1 -lwebsocket.js \
		--shell-file $(RAYLIB_SRC)/minshell.html -o build-web/index.html'

clean:
	rm -rf build build-win build-oldlinux build-x86 build-web
