# Standalone Modula Windows build using the workspace MinGW toolchain.
.DEFAULT_GOAL := all
.DELETE_ON_ERROR:

DEBUG ?= 1
COVERAGE ?= 0
BUILD ?= build-standard/native/tulip/obj

Q = $(if $(filter 1,$(V)),,@)
CP = cp
PYTHON ?= python3
SIZE ?= $(CROSS_COMPILE)size
ifneq ($(CROSS_COMPILE),)
CC = $(CROSS_COMPILE)gcc
endif

HEADER_BUILD = $(BUILD)/genhdr
PROG = $(BUILD)/tulip.exe
MAIN_OBJ = $(BUILD)/tulip/windows/main.o
AMY_CORE_DIR = $(BUILD)/amy_core
AMY_CORE_INPUTS = $(wildcard ../../amy/src/*.c ../../amy/src/*.h ../../amy/src/*.inc)

LVGL_BINDING_DIR = ../../lv_binding_micropython_tulip
LVGL_DIR = $(LVGL_BINDING_DIR)/lvgl
rwildcard = $(foreach d,$(wildcard $1*),$(call rwildcard,$d/,$2) $(filter $(subst *,%,$2),$d))

# Only the C runtime, platform, instrument, AMY and LVGL are inputs.
SRC_C = $(addprefix ../../tulip/windows/, \
    main.c win_console.c win_midi.c win_midi_bridge.c win_noju.c \
    native_lvgl.c native_storage.c)
SRC_C += $(addprefix ../../tulip/shared/, \
    desktop/unix_display.c polyfills.c smallfont.c bigfont.c display.c \
    keyscan.c amy_connector.c amy_voice_control.c modula/module.c modula/module_registry.c modula/preset.c modula/preset_worker.c modula/midi_settings.c modula/noju_module.c \
    modula_ui/header.c modula_ui/noju_view.c modula_ui/midi_input_view.c)
SRC_C += $(addprefix ../../amy/src/, \
    amy.c algorithms.c custom.c patches.c delay.c envelope.c filters.c \
    oscillators.c transfer.c sequencer.c pcm.c log2_exp2.c interp_partials.c \
    parse.c amy_midi.c instrument.c api.c midi_mappings.c note_output.c cv_trigger.c)
SRC_C += $(filter-out $(LVGL_DIR)/src/stdlib/micropython/%, \
    $(call rwildcard,$(LVGL_DIR)/src/,*.c))

ifeq ($(MODULAR),1)
SRC_C := $(filter-out %/win_noju.c %/noju_module.c %/module_registry.c %/module.c %/noju_view.c,$(SRC_C))
SRC_C += $(addprefix ../../instruments/sdk/,windows_loader.c product.c catalog.c switch.c session.c screen.c preset_view.c)
CFLAGS += -DMODULA_PRODUCT -I../../instruments/sdk
endif

# Keep object paths inside the configuration's build directory.
OBJ = $(patsubst ../../%.c,$(BUILD)/%.o,$(SRC_C)) $(BUILD)/win_miniaudio.o

INC = -I. -I$(BUILD) -I../shared -I../shared/desktop -I$(AMY_CORE_DIR) \
    -I$(LVGL_BINDING_DIR) -I$(LVGL_DIR)/src -I$(LVGL_DIR)/src/libs/lodepng $(SDL_INC)
CWARN = -Wall -Wno-error -Wextra -Wno-unused-parameter -Wno-unused-variable \
    -Wno-old-style-declaration -Wno-unused-but-set-parameter -Wpointer-arith \
    -Wno-float-conversion -Wno-missing-declarations -Wno-unused-but-set-variable \
    -Wno-sign-compare -Wno-gnu-variable-sized-type-not-at-end -Wno-undefined-internal \
    -Wno-double-promotion -Wno-unused-function
CFLAGS += $(INC) $(CWARN) -std=gnu99 -DUNIX -DTULIP_DESKTOP -DTULIP_WINDOWS_PORT \
    -DMODULA_NATIVE_LVGL -DLV_CONF_INCLUDE_SIMPLE \
    -D__USE_MINGW_ANSI_STDIO=1 -DAMY_NO_BUILTIN_PCM $(LV_CFLAGS) $(CFLAGS_EXTRA)
ifeq ($(DEBUG),1)
CFLAGS += -O0 -g
else
CFLAGS += -Os -DNDEBUG
endif
CFLAGS += -g -fdata-sections -ffunction-sections

LIB += $(SDL_LIB)
LIB += -lole32 -loleaut32 -limm32 -lversion -lsetupapi -lwinmm -lcfgmgr32 -lksuser -luuid
LIB += -lgdi32 -luser32 -lshell32 -lws2_32 -lbcrypt -lm
LIB += -Wl,-Bstatic -lwinpthread -Wl,-Bdynamic -static-libgcc
LDFLAGS += -Wl,--gc-sections -mwindows
IDENTITY_CONFIGURATION = $(if $(filter 1,$(DEBUG)),Debug,Release)
ifeq ($(COVERAGE),1)
IDENTITY_CONFIGURATION = Coverage
LDFLAGS += --coverage
# Keep vendored code and data out of the coverage counters.
$(filter-out %/u8g2_fonts.o %/u8fontdata.o %/smallfont.o %/bigfont.o,$(filter $(BUILD)/tulip/%.o,$(OBJ))): private CFLAGS += --coverage -fprofile-update=atomic
endif

.PHONY: all
all: $(PROG)

# GCC emits prerequisites for incremental rebuilds, including system headers.
$(AMY_CORE_DIR)/.prepared: $(AMY_CORE_INPUTS) ../../tools/prepare_amy_core.py ../../tools/amy_core_init_a3bd14b.patch ../../tools/amy_esp_i2s_a3bd14b.patch ../../tools/amy_lifecycle_b3c1a_a3bd14b.patch ../../tools/amy_live_edit_a3bd14b.patch
	$(Q)$(PYTHON) ../../tools/prepare_amy_core.py "$(AMY_CORE_DIR)"
	$(Q)touch "$@"

# Keep the existing object paths while compiling the checked local sources.
$(BUILD)/amy/src/%.o: $(AMY_CORE_DIR)/%.c $(AMY_CORE_DIR)/.prepared Makefile
	@echo "CC $<"
	$(Q)mkdir -p "$(dir $@)"
	$(Q)$(CC) $(CFLAGS) -MD -MP -MF "$(@:.o=.P)" -c "$<" -o "$@"

$(AMY_CORE_DIR)/%.c: $(AMY_CORE_DIR)/.prepared
	$(Q)test -f "$@"

$(OBJ): | $(AMY_CORE_DIR)/.prepared

$(BUILD)/%.o: ../../%.c Makefile
	@echo "CC $<"
	$(Q)mkdir -p "$(dir $@)"
	$(Q)$(CC) $(CFLAGS) -MD -MP -MF "$(@:.o=.P)" -c "$<" -o "$@"

$(BUILD)/win_miniaudio.o: $(BUILD)/win_miniaudio.c Makefile
	@echo "CC $<"
	$(Q)$(CC) $(CFLAGS) -MD -MP -MF "$(@:.o=.P)" -c "$<" -o "$@"

$(PROG): $(OBJ) Makefile
	$(file >$(BUILD)/link-args.txt,$(OBJ) $(LIB) $(LDFLAGS))
	@echo "LINK $@ (response file)"
	$(Q)$(CC) -o "$@" @$(BUILD)/link-args.txt
	$(Q)$(SIZE) "$@"

-include $(OBJ:.o=.P)

# Apply the Windows startup fix to a build-local copy of the pinned AMY source.
$(BUILD)/win_miniaudio.c: ../../amy/src/libminiaudio-audio.c win_miniaudio.patch
	$(Q)test "$$(git -C ../../amy hash-object src/libminiaudio-audio.c)" = 869555a144eebeba646029bab755fdd34607d447 || { echo "Windows audio patch requires the pinned AMY source"; exit 1; }
	$(Q)mkdir -p "$(dir $@)"
	$(Q)$(CP) "$<" "$@.next"
	$(Q)git -C ../.. apply --unidiff-zero --ignore-space-change --directory="$(patsubst $(abspath ../..)/%,%,$(abspath $(dir $@)))" tulip/windows/win_miniaudio.patch
	$(Q)mv -f "$@.next" "$@"

# Recompile the CLI and About panel when the build identity changes.
.PHONY: modula_identity_force
modula_identity_force:

$(HEADER_BUILD)/build_identity.h: modula_identity_force
	$(Q)$(PYTHON) ../../tools/build_identity.py --output $(HEADER_BUILD) --configuration $(IDENTITY_CONFIGURATION)

$(MAIN_OBJ) $(BUILD)/tulip/shared/modula_ui/header.o: $(HEADER_BUILD)/build_identity.h
