BUILD_DIR = build
TARGET = $(BUILD_DIR)/highfleet_proto

all: $(TARGET)

# Автоматически клонируем зависимости, если папок еще нет
deps/raylib:
	mkdir -p deps
	git clone --depth 1 --branch 6.2 https://github.com deps/raylib

deps/box2d:
	mkdir -p deps
	git clone --depth 1 --branch v3.2.0 https://github.com deps/box2d

deps: deps/raylib deps/box2d

# Конфигурируем CMake и компилируем
$(TARGET): deps src/main.c CMakeLists.txt
	cmake -B $(BUILD_DIR) -DCMAKE_BUILD_TYPE=Release
	cmake --build $(BUILD_DIR) -j$$(nproc)

run: $(TARGET)
	./$(TARGET)

clean:
	rm -rf $(BUILD_DIR)

distclean: clean
	rm -rf deps

.PHONY: all deps run clean distclean

