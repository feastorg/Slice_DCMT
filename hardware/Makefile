# KiBot targets for a BREAD board. Copy to hardware/Makefile and set PRJ_*.
#
# CAUTION: KiBot's -s/--skip-pre SKIPS the named preflight. So the ERC target
# must skip *drc*, and the DRC target must skip *erc*. The fleet shipped these
# inverted for months: every `erc` target ran DRC and every `drc` target ran ERC.
# Both checks still executed, so nothing was missed -- but every violation was
# reported under the wrong job name, which is exactly what made a broken DRC
# look like a passing one.
#
# -i/--invert-sel with no outputs named means "preflights only, no outputs".

KIBOT?=kibot
DEBUG?=
OUT_DIR=Generated
# The board's name for the JLC files: the GitHub repo in CI, else the folder above hardware/.
BOARD?=$(or $(notdir $(GITHUB_REPOSITORY)),$(notdir $(patsubst %/,%,$(dir $(CURDIR)))))
EXTRA_OPS=--banner -1 --log $(OUT_DIR)/kibot.log -E BOARD=$(BOARD) -E "SOURCE_STAMP=$(SOURCE_STAMP)" -E "SOURCE_STAMP_PATH=$(SOURCE_STAMP_PATH)" -E "SOURCE_STAMP_REV=$(SOURCE_STAMP_REV)" $(DEBUG)
# The JLC panel's PCB, made by the jlc_panel output, and the options for the KiBot run on it: its own log, and
# no preflights (ERC and DRC are for the board, and the first run did them).
PANEL_PCB=$(OUT_DIR)/Panel/$(BOARD)_panel.kicad_pcb
PANEL_OPS=--banner -1 --log $(OUT_DIR)/kibot_panel.log -E BOARD=$(BOARD) -E "SOURCE_STAMP=$(SOURCE_STAMP)" -E "SOURCE_STAMP_PATH=$(SOURCE_STAMP_PATH)" -E "SOURCE_STAMP_REV=$(SOURCE_STAMP_REV)" $(DEBUG) -s all
# bread-infra, for scripts/jlc_align.py and its table: CI checks it out beside the board as _bread-infra.
# For a local run, point it at a bread-infra clone: make pcb_fab INFRA=../../bread-infra
INFRA?=../_bread-infra
# The silkscreen's source stamp (scripts/source_stamp.py): computed once, when make starts and before KiBot
# writes anything, unless CI has already exported it for the whole job. Quoted when passed: it holds spaces.
ifeq ($(origin SOURCE_STAMP),undefined)
SOURCE_STAMP:=$(shell python3 $(INFRA)/scripts/source_stamp.py .. 2>/dev/null)
ifeq ($(SOURCE_STAMP),)
$(warning source stamp not computed (is INFRA=$(INFRA) a bread-infra clone?); the silkscreen says UNSTAMPED)
SOURCE_STAMP:=UNSTAMPED
endif
endif
# The stamp in two runs, for a board too narrow for one line (OpenHPID decision 14): the repo, then the revision
# and commit. A board prints ${SOURCE_STAMP}, or ${SOURCE_STAMP_PATH} and ${SOURCE_STAMP_REV}, apart if need be.
SOURCE_STAMP_PATH:=$(or $(firstword $(SOURCE_STAMP)),UNSTAMPED)
SOURCE_STAMP_REV:=$(or $(wordlist 2,$(words $(SOURCE_STAMP)),$(SOURCE_STAMP)),UNSTAMPED)
# Exported for pcb_fab's check that the stamp reached the panel (source_stamp.py --on-panel) and its order sheet.
export SOURCE_STAMP SOURCE_STAMP_PATH SOURCE_STAMP_REV
# A bare board, with no part for JLC to place, is ordered as the board itself (jlc_order.py --is-bare): its
# Gerber zip comes from the board run, not the panel, and the panel run makes only the CPL, which stays empty.
ifeq ($(origin BARE),undefined)
BARE_ANSWER:=$(shell python3 $(INFRA)/scripts/jlc_order.py .. --is-bare 2>/dev/null)
ifeq ($(BARE_ANSWER),)
$(warning could not tell whether the board is bare (is INFRA=$(INFRA) a bread-infra clone?); its Gerber zip comes from the panel)
endif
BARE:=$(filter bare,$(BARE_ANSWER))
endif
BOARD_JLC=$(if $(BARE),jlc_gerbers jlc_drill jlc_zip)
PANEL_JLC=$(if $(BARE),jlc_cpl,jlc_zip jlc_cpl jlc_panel_top jlc_panel_bottom)
# The panel run's KiBot config: config.kibot.yaml with the board's JLC rotations and origins (jlc_align.py).
JLC_ALIGN=$(OUT_DIR)/jlc_align.kibot.yaml
PRJ_SCH=BREAD_Slice.kicad_sch
PRJ_PCB=BREAD_Slice.kicad_pcb

.PHONY: erc drc sch_fab pcb_fab erc_and_fab drc_and_fab

# Run ERC only: skip the DRC preflight.
erc:
	$(KIBOT) $(EXTRA_OPS) -e $(PRJ_SCH) -b $(PRJ_PCB) -d $(OUT_DIR) -s drc -i

# Run DRC only: skip the ERC preflight.
drc:
	$(KIBOT) $(EXTRA_OPS) -e $(PRJ_SCH) -b $(PRJ_PCB) -d $(OUT_DIR) -s erc -i

sch_fab:
	$(KIBOT) $(EXTRA_OPS) -e $(PRJ_SCH) -b $(PRJ_PCB) -d $(OUT_DIR) \
		print_sch interactive_bom bom_html bom_csv

# pcb_fab also makes the JLC order files in Generated/JLC (docs/jlc-ordering.md): the BOM from the board,
# then the Gerber zip, the CPL and the renders from the JLC panel; a bare board's Gerber zip is the board's own.
# After the board run it checks that the source stamp reached the panel's silkscreen.
# It starts by checking every JLC part against JLC's own footprint (jlc_align.py): it fails on a part
# not yet checked or not aligned, and writes the alignment report, the panel run's rotation rules and the
# hand-assembly list.
# It ends with the order sheet (jlc_order.py), which also renames the Gerber zip when the stamp is no commit.
pcb_fab:
	python3 $(INFRA)/scripts/jlc_align.py check .. --kibot $(JLC_ALIGN) \
		--report $(OUT_DIR)/JLC/$(BOARD)_JLC_alignment.csv --hand $(OUT_DIR)/JLC/$(BOARD)_hand_assembly.csv
	$(KIBOT) $(EXTRA_OPS) -e $(PRJ_SCH) -b $(PRJ_PCB) -d $(OUT_DIR) \
		print_pcb gerbers excellon_drill gerber_drills position \
		board_top_png board_bottom_png \
		jlc_bom jlc_panel $(BOARD_JLC)
	python3 $(INFRA)/scripts/source_stamp.py --on-panel $(PRJ_PCB) $(PANEL_PCB)
	$(KIBOT) $(PANEL_OPS) -c $(JLC_ALIGN) -e $(PRJ_SCH) -b $(PANEL_PCB) -d $(OUT_DIR) $(PANEL_JLC)
	python3 $(INFRA)/scripts/jlc_order.py .. --out $(OUT_DIR) --board $(BOARD)

erc_and_fab:
	$(KIBOT) $(EXTRA_OPS) -e $(PRJ_SCH) -b $(PRJ_PCB) -d $(OUT_DIR) \
		print_sch interactive_bom bom_html bom_csv

drc_and_fab:
	$(KIBOT) $(EXTRA_OPS) -e $(PRJ_SCH) -b $(PRJ_PCB) -d $(OUT_DIR) \
		print_pcb gerbers excellon_drill gerber_drills position
