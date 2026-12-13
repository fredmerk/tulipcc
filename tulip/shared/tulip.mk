# tulip.mk

TULIP_EXTMOD_DIR = $(TOP)/../tulip/shared

# Tulip Desktop carries the Gamma9001 drum banks like the hardware and web
# builds: drums.bin is generated from the amy submodule and linked in as C data.
CFLAGS += -DGAMMA9001
EXTMOD_SRC_C += $(TOP)/../amy/build/drums_bin.c

$(TOP)/../amy/build/drums_bin.c: $(TOP)/../amy/sounds/gamma9001/manifest.json $(TOP)/../amy/amy/headers.py
	cd $(TOP)/../amy && python3 -m amy.headers gamma9001

EXTMOD_SRC_C += $(addprefix $(TOP)/../amy/src/, \
	amy.c \
	algorithms.c \
	custom.c \
	patches.c \
	delay.c \
	envelope.c \
	filters.c \
	oscillators.c \
	transfer.c \
	sequencer.c \
	pcm.c \
	log2_exp2.c \
	interp_partials.c \
	parse.c \
	amy_midi.c \
	instrument.c \
	api.c \
	midi_mappings.c \
	note_output.c \
	cv_trigger.c \
)

EXTMOD_SRC_C += $(addprefix $(TULIP_EXTMOD_DIR)/, \
	modtulip.c \
	polyfills.c \
	smallfont.c \
	bigfont.c \
	display.c \
	u8g2_fonts.c \
	u8fontdata.c \
	bresenham.c \
	ui.c \
	help.c \
	tulip_helpers.c \
	editor.c \
	keyscan.c \
	amy_connector.c \
	lodepng.c \
	$(if $(filter 1,$(MODULA_NATIVE_LVGL)),,tsequencer.c) \
	lvgl_u8g2.c \
	)

INC += -I$(TULIP_EXTMOD_DIR)
INC += -I$(TOP)/../amy/src



#$(BUILD)/tulip/%.o: CFLAGS += -Wno-maybe-uninitialized -Wno-pointer-arith -Wno-unused-but-set-variable -Wno-format -Wno-sign-compare -Wno-old-style-declaration
