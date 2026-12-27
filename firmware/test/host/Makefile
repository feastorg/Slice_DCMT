# Host tests: the real firmware sources (firmware/src) built with the host
# compiler against the real CRUMBS core, the contracts headers and
# bread-slice-core, with the Arduino core and the motor libraries stubbed
# (stubs/). The motor tests swap the motor-library stubs for the real
# DCMotorServo, DCMotorTacho and PID_v1 and drive a modelled motor
# (motor_sim.h). See README.md.
#
#   make            build and run every test: the stub tests for all four
#                   envs, then the motor tests
#   make test       the stub tests only
#   make motor      the motor tests only
#   make LIBDEPS=…  take CRUMBS, the contracts, the core and the motor
#                   libraries from another libdeps dir
#   make motor DCMS=… OUT=…  take DCMotorServo's src/ from another
#                   checkout, built apart from the default build
#
# The libraries come from PlatformIO's libdeps, so the tests use the
# versions the firmware builds with. Run `pio pkg install -e gen2_nano` in
# firmware/ first.

FW      ?= ../..
LIBDEPS ?= $(FW)/.pio/libdeps/gen2_nano
CRUMBS  := $(LIBDEPS)/CRUMBS/src
CONTRACTS := $(LIBDEPS)/bread-crumbs-contracts/include
CORE    := $(LIBDEPS)/bread-slice-core/src
DCMS    ?= $(LIBDEPS)/DCMotorServo/src
PID     := $(LIBDEPS)/PID
OUT     ?= build

CC      ?= cc
CXX     ?= c++
CFLAGS  := -std=c11 -O1 -g -DCRUMBS_MAX_HANDLERS=12
CXXFLAGS := -std=c++17 -O1 -g -DARDUINO=100 -DCRUMBS_MAX_HANDLERS=12 -DBSC_HOST_TEST

# One build per PlatformIO env: the same DCMT_HW_GEN and MCU macros, so the
# pin map, LED and speed-loop selection follow the same #if paths.
ENVS := gen1_nano gen2_nano gen1_nanoevery gen2_nanoevery gen1_nano_speed gen2_nano_speed
FLAGS_gen1_nano      := -DDCMT_HW_GEN=1 -D__AVR_ATmega328P__
FLAGS_gen2_nano      := -DDCMT_HW_GEN=2 -D__AVR_ATmega328P__
FLAGS_gen1_nanoevery := -DDCMT_HW_GEN=1 -D__AVR_ATmega4809__ -DARDUINO_ARCH_MEGAAVR
FLAGS_gen2_nanoevery := -DDCMT_HW_GEN=2 -D__AVR_ATmega4809__ -DARDUINO_ARCH_MEGAAVR
FLAGS_gen1_nano_speed := $(FLAGS_gen1_nano) -DDCMT_ENABLE_SPEED_LOOP=1
FLAGS_gen2_nano_speed := $(FLAGS_gen2_nano) -DDCMT_ENABLE_SPEED_LOOP=1

# The *_noenc envs: no encoder on either port, so open loop only. They run
# test_noenc and the stub tests that don't use a closed loop.
NOENC_ENVS := gen1_nano_noenc gen2_nano_noenc gen1_nanoevery_noenc gen2_nanoevery_noenc
NOENC      := -DDCMT_PORT1_INPUT=DCMT_INPUT_NONE -DDCMT_PORT2_INPUT=DCMT_INPUT_NONE
FLAGS_gen1_nano_noenc      := $(FLAGS_gen1_nano) $(NOENC)
FLAGS_gen2_nano_noenc      := $(FLAGS_gen2_nano) $(NOENC)
FLAGS_gen1_nanoevery_noenc := $(FLAGS_gen1_nanoevery) $(NOENC)
FLAGS_gen2_nanoevery_noenc := $(FLAGS_gen2_nanoevery) $(NOENC)

# The *_analog1 envs: port 1 analog, port 2 empty, so open loop only. They
# run test_analog and the stub tests the *_noenc envs run.
ANALOG_ENVS := gen1_nano_analog1 gen2_nano_analog1 gen1_nanoevery_analog1 gen2_nanoevery_analog1
ANALOG1     := -DDCMT_PORT1_INPUT=DCMT_INPUT_ANALOG -DDCMT_PORT2_INPUT=DCMT_INPUT_NONE
FLAGS_gen1_nano_analog1      := $(FLAGS_gen1_nano) $(ANALOG1)
FLAGS_gen2_nano_analog1      := $(FLAGS_gen2_nano) $(ANALOG1)
FLAGS_gen1_nanoevery_analog1 := $(FLAGS_gen1_nanoevery) $(ANALOG1)
FLAGS_gen2_nanoevery_analog1 := $(FLAGS_gen2_nanoevery) $(ANALOG1)

# The *_inv envs: one encoder port inverted each (#124), on each MCU. They
# run test_encoder_invert and test_dispatch.
INV_ENVS := gen1_nano_inv1 gen2_nanoevery_inv2
FLAGS_gen1_nano_inv1      := $(FLAGS_gen1_nano) -DDCMT_PORT1_ENCODER_INVERT=1
FLAGS_gen2_nanoevery_inv2 := $(FLAGS_gen2_nanoevery) -DDCMT_PORT2_ENCODER_INVERT=1
INV_SINGLE := test_encoder_invert test_dispatch test_encoder_caps

# The *_m2enc envs: port 1 empty, port 2 an encoder, so motor 2 alone can
# run closed loop (contracts#87, #88). They run test_encoder_caps,
# test_per_motor_modes and the hold tests.
M2ENC_ENVS := gen1_nano_m2enc gen2_nanoevery_m2enc
M2ENC      := -DDCMT_PORT1_INPUT=DCMT_INPUT_NONE -DDCMT_PORT2_INPUT=DCMT_INPUT_ENCODER
FLAGS_gen1_nano_m2enc      := $(FLAGS_gen1_nano) $(M2ENC)
FLAGS_gen2_nanoevery_m2enc := $(FLAGS_gen2_nanoevery) $(M2ENC)
M2ENC_SINGLE := test_encoder_caps test_per_motor_modes test_dispatch test_estop_hold test_watchdog_trip test_watchdog_lease test_hold_brakes test_status_led_hold test_serial_off test_serial_stale

# The *_m1enc envs: port 1 an encoder, port 2 empty (bread-crumbs-contracts#88):
# motor 1 runs closed loop beside an open-loop motor 2.
# gen1_nano_m1enc_speed builds the classic Nano's speed loop, as the
# platformio env of that name does.
M1ENC_ENVS := gen1_nano_m1enc_speed gen2_nanoevery_m1enc
M1ENC      := -DDCMT_PORT1_INPUT=DCMT_INPUT_ENCODER -DDCMT_PORT2_INPUT=DCMT_INPUT_NONE
FLAGS_gen1_nano_m1enc_speed := $(FLAGS_gen1_nano_speed) $(M1ENC)
FLAGS_gen2_nanoevery_m1enc  := $(FLAGS_gen2_nanoevery) $(M1ENC)
M1ENC_SINGLE := $(M2ENC_SINGLE)

INCLUDES := -Istubs -I. -I$(FW)/include -I$(CRUMBS) -I$(CRUMBS)/crc -I$(CONTRACTS) -I$(CORE)
FW_SRC   := $(wildcard $(FW)/src/*.cpp) $(wildcard $(CORE)/*.cpp)
# Every firmware header, src/ included, so a change to one rebuilds the tests.
FW_HDR   := $(wildcard $(FW)/include/*.h $(FW)/src/*.h)
CRUMBS_SRC := $(CRUMBS)/core/crumbs_core.c $(CRUMBS)/crc/crumbs_crc.c $(CRUMBS)/crc/crc8_nibble.c
CRUMBS_OBJ := $(OUT)/crumbs_core.o $(OUT)/crumbs_crc.o $(OUT)/crc8_nibble.o
# test_status_led runs once per e-stop case (the test target); the others
# run once.
SINGLE   := test_per_motor_modes test_dispatch test_mode_pwm test_applied_pwm test_serial_burst test_speed_ff test_tunings_change test_estop_hold test_watchdog_trip test_serial_numbers test_setpoint_loop test_watchdog_lease test_stall_fault test_hold_brakes test_status_led_hold test_encoder_invert test_hold_past_i16 test_encoder_caps test_speed_max_pwm test_serial_off test_serial_stale
TESTS    := $(SINGLE) test_status_led
NOENC_SINGLE := test_noenc test_per_motor_modes test_dispatch test_speed_ff test_serial_burst test_estop_hold test_watchdog_trip test_watchdog_lease test_hold_brakes test_status_led_hold test_encoder_caps test_serial_off test_serial_stale
NOENC_TESTS  := $(NOENC_SINGLE) test_status_led
ANALOG_SINGLE := test_analog $(filter-out test_noenc,$(NOENC_SINGLE))
ANALOG_TESTS  := $(ANALOG_SINGLE) test_status_led

.PHONY: all test motor clean check-libdeps check-motor-libdeps FORCE
all: test motor

check-libdeps:
	@test -f $(CRUMBS)/crumbs.h || { echo "CRUMBS not found at $(CRUMBS): run 'pio pkg install -e gen2_nano' in firmware/, or set LIBDEPS" >&2; exit 1; }
	@test -d $(CONTRACTS)/bread || { echo "contracts not found at $(CONTRACTS)" >&2; exit 1; }
	@test -f $(CORE)/bread_slice_core.h || { echo "bread-slice-core not found at $(CORE)" >&2; exit 1; }

check-motor-libdeps: check-libdeps
	@test -f $(DCMS)/DCMotorTacho.cpp || { echo "DCMotorServo not found at $(DCMS)" >&2; exit 1; }
	@test -f $(PID)/PID_v1.cpp || { echo "PID not found at $(PID)" >&2; exit 1; }

# pio pkg install keeps a release archive's mtimes, so a library installed
# by a pin change can look older than what was built from the last one. The
# stamp holds the installed versions and is rewritten only when one changes,
# so everything built from libdeps depends on it.
STAMP := $(OUT)/libdeps.stamp
$(STAMP): FORCE | check-libdeps
	@mkdir -p $(OUT)
	@for f in "$(LIBDEPS)"/*/.piopm; do if [ -f "$$f" ]; then cat "$$f"; fi; done > $@.new
	@if cmp -s $@.new $@; then rm $@.new; else mv $@.new $@; fi

$(OUT)/%.o: $(CRUMBS)/core/%.c $(STAMP) | check-libdeps
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -I$(CRUMBS) -I$(CRUMBS)/crc -c $< -o $@
$(OUT)/%.o: $(CRUMBS)/crc/%.c $(STAMP) | check-libdeps
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -I$(CRUMBS) -I$(CRUMBS)/crc -c $< -o $@

# $(1) env, $(2) test
define TEST_template
$(OUT)/$(1)/$(2): $(2).cpp host.cpp host.h $(FW_SRC) $(FW_HDR) $(wildcard stubs/*.h stubs/avr/*.h) $(CRUMBS_OBJ) $(STAMP)
	@mkdir -p $(OUT)/$(1)
	$(CXX) $(CXXFLAGS) $(FLAGS_$(1)) $(INCLUDES) $(2).cpp host.cpp $(FW_SRC) $(CRUMBS_OBJ) -o $$@
endef
$(foreach e,$(ENVS),$(foreach t,$(TESTS),$(eval $(call TEST_template,$(e),$(t)))))
$(foreach e,$(NOENC_ENVS),$(foreach t,$(NOENC_TESTS),$(eval $(call TEST_template,$(e),$(t)))))
$(foreach e,$(ANALOG_ENVS),$(foreach t,$(ANALOG_TESTS),$(eval $(call TEST_template,$(e),$(t)))))
$(foreach e,$(INV_ENVS),$(foreach t,$(INV_SINGLE),$(eval $(call TEST_template,$(e),$(t)))))
$(foreach e,$(M2ENC_ENVS),$(foreach t,$(M2ENC_SINGLE),$(eval $(call TEST_template,$(e),$(t)))))
$(foreach e,$(M1ENC_ENVS),$(foreach t,$(M1ENC_SINGLE),$(eval $(call TEST_template,$(e),$(t)))))

BINS := $(foreach e,$(ENVS),$(foreach t,$(TESTS),$(OUT)/$(e)/$(t)))
NOENC_BINS := $(foreach e,$(NOENC_ENVS),$(foreach t,$(NOENC_TESTS),$(OUT)/$(e)/$(t)))
ANALOG_BINS := $(foreach e,$(ANALOG_ENVS),$(foreach t,$(ANALOG_TESTS),$(OUT)/$(e)/$(t)))
INV_BINS := $(foreach e,$(INV_ENVS),$(foreach t,$(INV_SINGLE),$(OUT)/$(e)/$(t)))
M2ENC_BINS := $(foreach e,$(M2ENC_ENVS),$(foreach t,$(M2ENC_SINGLE),$(OUT)/$(e)/$(t)))
M1ENC_BINS := $(foreach e,$(M1ENC_ENVS),$(foreach t,$(M1ENC_SINGLE),$(OUT)/$(e)/$(t)))

# Runs every binary, prints each result line, and fails if any test failed.
test: $(BINS) $(NOENC_BINS) $(ANALOG_BINS) $(INV_BINS) $(M2ENC_BINS) $(M1ENC_BINS)
	@status=0; \
	for e in $(ENVS); do \
	  for t in $(SINGLE); do \
	    echo "== $$e: $$t"; $(OUT)/$$e/$$t || status=1; \
	  done; \
	  for line in released held; do \
	    echo "== $$e: test_status_led $$line"; $(OUT)/$$e/test_status_led $$line || status=1; \
	  done; \
	done; \
	for e in $(NOENC_ENVS); do \
	  for t in $(NOENC_SINGLE); do \
	    echo "== $$e: $$t"; $(OUT)/$$e/$$t || status=1; \
	  done; \
	  for line in released held; do \
	    echo "== $$e: test_status_led $$line"; $(OUT)/$$e/test_status_led $$line || status=1; \
	  done; \
	done; \
	for e in $(ANALOG_ENVS); do \
	  for t in $(ANALOG_SINGLE); do \
	    echo "== $$e: $$t"; $(OUT)/$$e/$$t || status=1; \
	  done; \
	  for line in released held; do \
	    echo "== $$e: test_status_led $$line"; $(OUT)/$$e/test_status_led $$line || status=1; \
	  done; \
	done; \
	for e in $(INV_ENVS); do \
	  for t in $(INV_SINGLE); do \
	    echo "== $$e: $$t"; $(OUT)/$$e/$$t || status=1; \
	  done; \
	done; \
	for e in $(M2ENC_ENVS); do \
	  for t in $(M2ENC_SINGLE); do \
	    echo "== $$e: $$t"; $(OUT)/$$e/$$t || status=1; \
	  done; \
	done; \
	for e in $(M1ENC_ENVS); do \
	  for t in $(M1ENC_SINGLE); do \
	    echo "== $$e: $$t"; $(OUT)/$$e/$$t || status=1; \
	  done; \
	done; \
	exit $$status

clean:
	rm -rf $(OUT)

# ---- Motor tests ----
# The real DCMotorServo, DCMotorTacho and PID_v1 in place of the stubs: their
# directories come before stubs/ on the include path, so main.cpp's
# <DCMotorServo.h> and <DCMotorTacho.h> are the library's. The Arduino core,
# LMD18200 and Encoder stay stubbed; motor_sim.cpp models the motor between
# them. Built for the envs that build the speed loop (DCMT_ENABLE_SPEED_LOOP
# defaults to 1 on the Nano Every only).
MOTOR_ENVS  := gen1_nanoevery gen2_nanoevery
# test_speed_entry_62 and test_stall_fault_64 run once per case (the motor
# target); the others run once.
MOTOR_SINGLE := test_speed_baseline_90 test_stall_release_89 test_speed_zero_reads_0
MOTOR_TESTS := $(MOTOR_SINGLE) test_speed_entry_62 test_stall_fault_64
MOTOR_INCLUDES := -I$(DCMS) -I$(PID) $(INCLUDES)
MOTOR_SRC   := motor_sim.cpp $(wildcard $(DCMS)/*.cpp) $(PID)/PID_v1.cpp

# $(1) env, $(2) test
define MOTOR_template
$(OUT)/$(1)/$(2): $(2).cpp host.cpp host.h motor_sim.cpp motor_sim.h $(FW_SRC) $(MOTOR_SRC) $(wildcard $(DCMS)/*.h) $(FW_HDR) $(wildcard stubs/*.h stubs/avr/*.h) $(CRUMBS_OBJ) $(STAMP) | check-motor-libdeps
	@mkdir -p $(OUT)/$(1)
	$(CXX) $(CXXFLAGS) $(FLAGS_$(1)) $(MOTOR_INCLUDES) $(2).cpp host.cpp $(FW_SRC) $(MOTOR_SRC) $(CRUMBS_OBJ) -o $$@
endef
$(foreach e,$(MOTOR_ENVS),$(foreach t,$(MOTOR_TESTS),$(eval $(call MOTOR_template,$(e),$(t)))))

MOTOR_BINS := $(foreach e,$(MOTOR_ENVS),$(foreach t,$(MOTOR_TESTS),$(OUT)/$(e)/$(t)))

motor: $(MOTOR_BINS)
	@status=0; \
	for e in $(MOTOR_ENVS); do \
	  for t in $(MOTOR_SINGLE); do \
	    echo "== $$e: $$t"; $(OUT)/$$e/$$t || status=1; \
	  done; \
	  for c in reverse forward sweep; do \
	    echo "== $$e: test_speed_entry_62 $$c"; $(OUT)/$$e/test_speed_entry_62 $$c || status=1; \
	  done; \
	  for c in speed_held position_rest position_held speed_10; do \
	    echo "== $$e: test_stall_fault_64 $$c"; $(OUT)/$$e/test_stall_fault_64 $$c || status=1; \
	  done; \
	done; \
	exit $$status
