# SPDX-License-Identifier: MPL-2.0
# GarageBook for NBT Manager. Targets:
#   test              everything that runs on a desktop: the book, the store,
#                     the screens, their drawing, the launches, the package
#   test-asan         the same (not the package) under AddressSanitizer and UBSan
#   host              build/nbt-garagebook-host (Linux, X11)
#   bench             times with a full book, on this computer
#   gallery           the screens as pictures in build/gallery
#   module            build/nbt-garagebook.so, the head unit's payload:
#                     NBT Evo, or with QNX_CPU=x86 the original NBT (then in
#                     build-x86, unless BUILD_DIR says otherwise)
#   package           the signed package (APP_KEY; APP_VERSION, APP_SEQ)
#   check-static-init nothing of ours runs before main
#   notice            legal/NOTICE.txt (notice-check: it is current)
#   format, clean
SHELL := /bin/bash
.DEFAULT_GOAL := all

APP := garagebook
ifeq ($(QNX_CPU),x86)
BUILD_DIR ?= build-x86
endif
BUILD_DIR ?= build
OBJ_DIR := $(BUILD_DIR)/obj

APP_VERSION ?= $(shell cat release/version)
APP_SEQ ?= 1
APP_KEY ?=
# Sibling checkouts: the SDK at the commit in release/sdk.ref (built into
# $(BUILD_DIR)/sdk), and NBT Manager, only for the package.
NBT_SDK_DIR ?= ../sdk
NBT_MGR_DIR ?= ../manager
CXX ?= g++
PYTHON ?= python3

NBT_SDK_BUILD_DIR := $(abspath $(BUILD_DIR))/sdk
include $(NBT_SDK_DIR)/nbt-sdk.mk
stamp = $(OBJ_DIR)/$(1).stamp

BOOK_SRC := $(wildcard src/core/*.cpp src/store/*.cpp) src/ui/format.cpp src/ui/notebook.cpp src/ui/pages.cpp
APP_SRC := $(BOOK_SRC) src/ui/paint.cpp src/app/phone.cpp src/main.cpp
UNIT_TESTS := test_core test_store test_ui
DESK := $(UNIT_TESTS) bench

APP_INC := $(NBT_SDK_INC) $(NBT_SDK_UI_INC) -Isrc -DGARAGE_VERSION='"$(APP_VERSION)"'
WARN := -std=c++11 -O2 -Wall -Wextra -Werror -Wno-format-truncation -fno-exceptions -fno-rtti
ASAN_FLAGS := -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer
HOST_COMPILE = $(CXX) $(APP_INC) $(WARN) $(CXXFLAGS)
ASAN_COMPILE = $(HOST_COMPILE) $(ASAN_FLAGS)
# The tests use the standard library, with its exceptions.
TEST_FLAGS := -Itests -fexceptions
objs = $(patsubst %.cpp,$(OBJ_DIR)/$(1)/%.o,$(2))

HOST_APP := $(BUILD_DIR)/nbt-$(APP)-host
ASAN_APP := $(BUILD_DIR)/nbt-$(APP)-asan

.PHONY: all host test test-asan bench gallery check-static-init format module package notice notice-check clean
.SECONDARY:
all: host

# --- Linux ---
$(OBJ_DIR)/host/%.o: %.cpp $(call stamp,host)
	@mkdir -p $(dir $@)
	$(HOST_COMPILE) $(if $(filter tests/%,$<),$(TEST_FLAGS)) -MMD -MP -c $< -o $@
$(OBJ_DIR)/asan/%.o: %.cpp $(call stamp,asan)
	@mkdir -p $(dir $@)
	$(ASAN_COMPILE) $(if $(filter tests/%,$<),$(TEST_FLAGS)) -MMD -MP -c $< -o $@

$(HOST_APP): $(call objs,host,$(APP_SRC)) $(NBT_SDK_UI_HOST_LIBS)
	$(CXX) $^ $(LDFLAGS) $(NBT_SDK_HOST_LDLIBS) -o $@
$(ASAN_APP): $(call objs,asan,$(APP_SRC)) $(NBT_SDK_UI_ASAN_LIBS)
	$(CXX) $(ASAN_FLAGS) $^ $(LDFLAGS) $(NBT_SDK_HOST_LDLIBS) -o $@
host: $(HOST_APP)

# --- Tests ---
$(addprefix $(BUILD_DIR)/tests/host/,$(DESK)): $(BUILD_DIR)/tests/host/%: $(OBJ_DIR)/host/tests/%.o $(call objs,host,$(BOOK_SRC))
	@mkdir -p $(dir $@)
	$(CXX) $^ -o $@
$(addprefix $(BUILD_DIR)/tests/asan/,$(UNIT_TESTS)): $(BUILD_DIR)/tests/asan/%: $(OBJ_DIR)/asan/tests/%.o $(call objs,asan,$(BOOK_SRC))
	@mkdir -p $(dir $@)
	$(CXX) $(ASAN_FLAGS) $^ -o $@
GALLERY_SRC := $(BOOK_SRC) src/ui/paint.cpp tests/render_gallery.cpp
$(BUILD_DIR)/tests/host/render_gallery: $(call objs,host,$(GALLERY_SRC)) $(NBT_SDK_UI_HOST_LIBS)
	@mkdir -p $(dir $@)
	$(CXX) $^ $(NBT_SDK_HOST_LDLIBS) -o $@
$(BUILD_DIR)/tests/asan/render_gallery: $(call objs,asan,$(GALLERY_SRC)) $(NBT_SDK_UI_ASAN_LIBS)
	@mkdir -p $(dir $@)
	$(CXX) $(ASAN_FLAGS) $^ $(NBT_SDK_HOST_LDLIBS) -o $@

RUN_TESTS = set -e; for t in $(UNIT_TESTS) render_gallery; do $(BUILD_DIR)/tests/$(1)/$$t; done
test: $(HOST_APP) $(addprefix $(BUILD_DIR)/tests/host/,$(UNIT_TESTS) render_gallery)
	@$(call RUN_TESTS,host)
	NBT_GARAGEBOOK_APP=$(abspath $(HOST_APP)) NBT_MGR_DIR=$(abspath $(NBT_MGR_DIR)) NBT_SDK_DIR=$(NBT_SDK_ROOT) \
		$(PYTHON) -m unittest discover -s tests -v
test-asan: export ASAN_OPTIONS := detect_leaks=0
test-asan: export UBSAN_OPTIONS := halt_on_error=1:print_stacktrace=1
test-asan: $(ASAN_APP) $(addprefix $(BUILD_DIR)/tests/asan/,$(UNIT_TESTS) render_gallery)
	@$(call RUN_TESTS,asan)
	NBT_GARAGEBOOK_APP=$(abspath $(ASAN_APP)) $(PYTHON) -m unittest discover -s tests -v -k Launch

bench: $(BUILD_DIR)/tests/host/bench
	$<

gallery: $(BUILD_DIR)/tests/host/render_gallery
	@mkdir -p $(BUILD_DIR)/gallery
	$< $(BUILD_DIR)/gallery
	$(PYTHON) tools/ppm_to_png.py $(BUILD_DIR)/gallery

check-static-init: $(call objs,host,$(APP_SRC))
	@set -e; for obj in $^; do \
		ctors="$$(readelf -SW "$$obj" | grep -E '\.init_array|\.ctors' || true)"; \
		if test -n "$$ctors"; then echo "ERROR: static constructor in $$obj"; exit 1; fi; \
	done; echo "OK: no static constructor in our objects"
	+@$(NBT_SDK_MAKE) check-static-init

format:
	clang-format -i $(wildcard src/*.cpp src/*/*.cpp src/*/*.hpp tests/*.cpp tests/*.hpp)

# --- The head unit ("make -C ../sdk toolchain" once) ---
MOD_APP := $(BUILD_DIR)/nbt-$(APP).so
MOD_COMPILE = $(NBT_MOD_CXX) $(NBT_MOD_CXXFLAGS) -O2 -std=c++11 -Wall -Wextra -Werror -fno-exceptions -fno-rtti $(APP_INC)
$(OBJ_DIR)/mod/%.o: %.cpp $(call stamp,mod) | nbt-sdk-mod
	@mkdir -p $(dir $@)
	$(MOD_COMPILE) -MMD -MP -c $< -o $@
MOD_OBJ := $(call objs,mod,$(APP_SRC))
$(MOD_APP): $(MOD_OBJ) $(NBT_SDK_MOD_DEPS)
	$(call nbt_module_link,$@,$(MOD_OBJ),MPL-2.0)
module: $(MOD_APP)

# --- The signed package, described by release/package.args ---
# NBT Manager installs each of the two only on its own head unit.
PACKAGE_PLATFORM := $(if $(filter x86,$(QNX_CPU)),qnx6.5-x86,qnx6.5-armv7le)
PACKAGE_INPUT ?= $(MOD_APP)
PACKAGE := $(BUILD_DIR)/$(APP)-$(APP_VERSION).nbt
package: $(PACKAGE_INPUT)
	@test -f "$(APP_KEY)" || { echo "APP_KEY must name the RSA signing key"; exit 1; }
	@test -f "$(NBT_MGR_DIR)/tools/package.py" || { echo "NBT_MGR_DIR=$(NBT_MGR_DIR) has no tools/package.py"; exit 1; }
	rm -f $(PACKAGE)
	$(PYTHON) $(NBT_MGR_DIR)/tools/package.py @release/package.args --version "$(APP_VERSION)" \
		--sequence "$(APP_SEQ)" --platform $(PACKAGE_PLATFORM) --assets legal --key "$(APP_KEY)" --output $(PACKAGE) $(PACKAGE_INPUT)

notice:
	NBT_SDK_DIR=$(NBT_SDK_ROOT) NBT_TOOLCHAIN=$(NBT_TOOLCHAIN) $(PYTHON) tools/make_notice.py
notice-check:
	NBT_SDK_DIR=$(NBT_SDK_ROOT) NBT_TOOLCHAIN=$(NBT_TOOLCHAIN) $(PYTHON) tools/make_notice.py --check

clean:
	rm -rf $(BUILD_DIR)

-include $(shell find $(OBJ_DIR) -name '*.d' 2>/dev/null)
$(call nbt_stamp,$(call stamp,host),$(HOST_COMPILE) $(TEST_FLAGS),$(CXX))
$(call nbt_stamp,$(call stamp,asan),$(ASAN_COMPILE) $(TEST_FLAGS),$(CXX))
$(call nbt_stamp,$(call stamp,mod),$(MOD_COMPILE),,$(NBT_TOOLCHAIN)/VERSION)
