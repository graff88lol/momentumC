BUILD_DIR  := build
DEPS_DIR   := deps
RAYLIB_TAG := 6.2
BOX2D_TAG  := v3.2.0
NPROC      := $(shell nproc 2>/dev/null || echo 4)

.PHONY: all server client run-server run-client clean distclean

all: $(BUILD_DIR)/server $(BUILD_DIR)/client

$(DEPS_DIR)/raylib:
	@mkdir -p $(DEPS_DIR)
	git clone --depth 1 --branch $(RAYLIB_TAG) https://github.com $@

$(DEPS_DIR)/box2d:
	@mkdir -p $(DEPS_DIR)
	git clone --depth 1 --branch $(BOX2D_TAG) https://github.com $@

$(BUILD_DIR)/Makefile: CMakeLists.txt $(DEPS_DIR)/raylib $(DEPS_DIR)/box2d
	cmake -B $(BUILD_DIR) -DCMAKE_BUILD_TYPE=Release

$(BUILD_DIR)/server $(BUILD_DIR)/client: $(BUILD_DIR)/Makefile $(wildcard src/*.c src/*.h)
	cmake --build $(BUILD_DIR) -j$(NPROC)

server: $(BUILD_DIR)/server
client: $(BUILD_DIR)/client

run-server: server
	./$(BUILD_DIR)/server

run-client: client
	./$(BUILD_DIR)/client

clean:
	rm -rf $(BUILD_DIR)

distclean: clean
	rm -rf $(DEPS_DIR)

