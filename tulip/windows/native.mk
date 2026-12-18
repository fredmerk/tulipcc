# Native Windows build with w64devkit and Git Bash (no Docker required).
include Makefile

ifneq ($(MODULA_NATIVE_LVGL),1)
empty :=
space := $(empty) $(empty)

# Keep the complete source list outside Windows' command-line length limit.
define newline


endef
$(HEADER_BUILD)/qstr.i.last: $(SRC_QSTR) $(QSTR_GLOBAL_DEPENDENCIES) | $(QSTR_GLOBAL_REQUIREMENTS)
	$(file >$(HEADER_BUILD)/qstr-args.txt,$(subst $(space),$(newline),pp $(CPP) output $@ cflags $(QSTR_GEN_CFLAGS) cxxflags $(QSTR_GEN_CXXFLAGS) sources $^ dependencies $(QSTR_GLOBAL_DEPENDENCIES) changed_sources $?))
	$(ECHO) "GEN $@ (response file)"
	$(Q)$(PYTHON) native_qstr.py $(PY_SRC)/makeqstrdefs.py $(HEADER_BUILD)/qstr-args.txt

$(BUILD)/$(PROG): $(OBJ)
	$(file >$(BUILD)/link-args.txt,$(OBJ) $(LIB) $(LDFLAGS))
	$(ECHO) "LINK $@ (response file)"
	$(Q)$(CC) -o $@ @$(BUILD)/link-args.txt
	$(Q)$(SIZE) $@

# makemanifest only checks the Python inputs when reusing its output. Changes
# to the C module set also change the shared string table used by frozen code.
$(BUILD)/frozen_content.c: FORCE $(BUILD)/genhdr/qstrdefs.generated.h $(BUILD)/genhdr/root_pointers.h | $(MICROPY_MPYCROSS_DEPENDENCY)
	$(Q)$(PYTHON) -c "from pathlib import Path; p=Path('$@'); h=Path('$(HEADER_BUILD)/qstrdefs.generated.h'); p.unlink() if p.exists() and h.stat().st_mtime > p.stat().st_mtime else None"
	$(Q)$(MAKE_MANIFEST) -o $@ $(MANIFEST_VARIABLES) -b "$(BUILD)" $(if $(MPY_CROSS_FLAGS),-f"$(MPY_CROSS_FLAGS)",) --mpy-tool-flags="$(MPY_TOOL_FLAGS)" $(FROZEN_MANIFEST)
endif
