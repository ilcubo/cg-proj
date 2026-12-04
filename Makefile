# Thin wrapper over CMake presets. Usage: make [target] [PRESET=debug|release|ci] [ARGS="..."]
PRESET ?= debug
ARGS ?=
BUILD_DIR := build/$(PRESET)
EXE := $(BUILD_DIR)/ckmpm
CLANG_FORMAT ?= clang-format

.DEFAULT_GOAL := build
.PHONY: configure build release run selftest test lsp format package clean

# Configure on first use; `make configure` forces a re-run.
$(BUILD_DIR)/CMakeCache.txt:
	cmake --preset $(PRESET)
	@$(MAKE) --no-print-directory lsp PRESET=$(PRESET)

configure:
	cmake --preset $(PRESET)
	@$(MAKE) --no-print-directory lsp PRESET=$(PRESET)

build: $(BUILD_DIR)/CMakeCache.txt
	cmake --build --preset $(PRESET)

release:
	@$(MAKE) --no-print-directory build PRESET=release

run: build
	$(EXE) $(ARGS)

selftest: build
	$(EXE) --selftest

test: build
	ctest --preset $(PRESET)

lsp:
	@if [ -f $(BUILD_DIR)/compile_commands.json ]; then \
		ln -sf $(BUILD_DIR)/compile_commands.json compile_commands.json; \
	else \
		echo "lsp: $(BUILD_DIR)/compile_commands.json not found; run 'make configure PRESET=$(PRESET)' first"; \
	fi

format:
	find src tests -name '*.cpp' -o -name '*.hpp' | xargs $(CLANG_FORMAT) -i

# Release archive: always built from fetched (pinned) dependencies, so SDL3 is linked statically.
package:
	cmake --preset release -DCKMPM_USE_SYSTEM_DEPS=OFF
	cmake --build --preset release
	cd build/release && cpack

clean:
	rm -rf $(BUILD_DIR)
	@if [ -L compile_commands.json ] && [ ! -e compile_commands.json ]; then rm -f compile_commands.json; fi
