# Host tests: the firmware built with the host compiler against the real
# bread-slice-core, with the Arduino core stubbed (stubs/). The core comes from
# PlatformIO's libdeps, so run `pio pkg install -e nano` in firmware/ first, or
# point CORE at a checkout's src/.
CORE     ?= ../../.pio/libdeps/nano/bread-slice-core/src
OUT      ?= build
CXX      ?= c++
CXXFLAGS := -std=c++17 -O1 -g -Wall -DARDUINO=100 -DBSC_HOST_TEST
INCLUDES := -Istubs -I. -I../../include -I$(CORE)
TESTS    := $(basename $(wildcard test_*.cpp))

.PHONY: test clean FORCE
test: $(addprefix $(OUT)/,$(TESTS))
	@status=0; for t in $^; do $$t || status=1; done; exit $$status

# Always rebuilt: a test includes the firmware source itself.
$(OUT)/%: %.cpp FORCE
	@test -f $(CORE)/bread_slice_core.h || { echo "bread-slice-core not found at $(CORE)" >&2; exit 1; }
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) $(INCLUDES) $< $(wildcard $(CORE)/*.cpp) -o $@

clean:
	rm -rf $(OUT)
