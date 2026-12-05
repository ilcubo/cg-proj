# Thin wrapper over CMake presets. Usage: make [target] [PRESET=debug|release|ci] [ARGS="..."]
PRESET ?= debug
ARGS ?=
BUILD_DIR := build/$(PRESET)
EXE := $(BUILD_DIR)/ckmpm

.DEFAULT_GOAL := build
.PHONY: configure build release run selftest test lsp format hooks lint package clean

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

# clang-format at the version pinned in .pre-commit-config.yaml (the hooks and CI use the same).
# pre-commit exits 1 when it rewrote files; the second run then passes unless something is wrong.
format:
	pre-commit run clang-format --all-files || pre-commit run clang-format --all-files

# Git hooks (format + lint on commit). One-time: pipx install pre-commit, then make hooks.
hooks:
	pre-commit install

# Every hook on the whole tree, as CI does. clang-tidy needs compile_commands.json (make configure).
lint:
	pre-commit run --all-files

# Release archive: the release preset always uses fetched (pinned) dependencies, so SDL3 is
# linked statically.
package:
	cmake --preset release
	cmake --build --preset release
	cd build/release && cpack

clean:
	rm -rf $(BUILD_DIR)
	@if [ -L compile_commands.json ] && [ ! -e compile_commands.json ]; then rm -f compile_commands.json; fi
