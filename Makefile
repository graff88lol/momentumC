PROJECT    := highfleet_proto
BUILD_DIR  := build
SRC_DIR    := src
DEPS_DIR   := deps
TARGET     := $(BUILD_DIR)/$(PROJECT)

# Автоматически находим все исходники и заголовки
SRCS       := $(wildcard $(SRC_DIR)/*.c)
HDRS       := $(wildcard $(SRC_DIR)/*.h)

# Версии зависимостей
RAYLIB_TAG := 6.2
BOX2D_TAG  := v3.2.0

NPROC      := $(shell nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)

.PHONY: all run debug release clean distclean

all: release

# Скачиваем зависимости только если папок еще нет
$(DEPS_DIR)/raylib:
	@mkdir -p $(DEPS_DIR)
	git clone --depth 1 --branch $(RAYLIB_TAG) https://github.com $@

$(DEPS_DIR)/box2d:
	@mkdir -p $(DEPS_DIR)
	git clone --depth 1 --branch $(BOX2D_TAG) https://github.com $@

# Конфигурация CMake запускается только при изменении CMakeLists.txt или списка файлов
$(BUILD_DIR)/Makefile: CMakeLists.txt $(SRCS) $(DEPS_DIR)/raylib $(DEPS_DIR)/box2d
	cmake -B $(BUILD_DIR) -DCMAKE_BUILD_TYPE=Release

# Сборка бинарника
$(TARGET): $(BUILD_DIR)/Makefile $(SRCS) $(HDRS)
	cmake --build $(BUILD_DIR) -j$(NPROC)

release: $(TARGET)

debug: $(DEPS_DIR)/raylib $(DEPS_DIR)/box2d
	cmake -B $(BUILD_DIR) -DCMAKE_BUILD_TYPE=Debug
	cmake --build $(BUILD_DIR) -j$(NPROC)

run: $(TARGET)
	./$(TARGET)

clean:
	rm -rf $(BUILD_DIR)

distclean: clean
	rm -rf $(DEPS_DIR)

