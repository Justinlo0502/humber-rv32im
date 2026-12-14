# Fetch-stage unit test. Run from the repo root:
#   make -C sim/fetch        build and run
#   make -C sim/fetch clean
# Needs: source ~/tools/oss-cad-suite/environment
#
# Same flow as sim/immgen/Makefile. The top module is a test-only wrapper
# (humber_fetch_tb_top.sv) holding two humber_fetch instances and their
# sync-read memory models.
#
# FETCH_SRC and BUILD can be overridden, e.g. to build a mutant copy of the
# DUT into its own directory:
#   make -C sim/fetch FETCH_SRC=/path/to/mutant.sv BUILD=/path/to/build
# VFLAGS_EXTRA passes extra Verilator flags.

BUILD     ?= ../../build/fetch
SRC       := ../../src/core
FETCH_SRC ?= $(SRC)/humber_fetch.sv

RTL := $(FETCH_SRC) humber_fetch_tb_top.sv

.PHONY: all run clean
all: run

$(BUILD)/Vhumber_fetch_tb_top: $(RTL) fetch_tb.cpp
	mkdir -p $(BUILD)
	verilator --cc --exe --build -Wall $(VFLAGS_EXTRA) \
	    --top-module humber_fetch_tb_top \
	    --Mdir $(BUILD) $(RTL) fetch_tb.cpp -j 8

# The testbench's exit code (0 = all checks passed) becomes make's result.
run: $(BUILD)/Vhumber_fetch_tb_top
	$(BUILD)/Vhumber_fetch_tb_top

clean:
	rm -rf $(BUILD)
