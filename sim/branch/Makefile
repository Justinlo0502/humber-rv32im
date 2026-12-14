# Branch comparator unit test. Run from the repo root:
#   make -C sim/branch        build and run
#   make -C sim/branch clean
# Needs: source ~/tools/oss-cad-suite/environment
# -Wno-UNUSEDPARAM: the package opcode constants are not used by this module.

BUILD := ../../build/branch
SRC   := ../../src/core

RTL   := $(SRC)/humber_pkg.sv $(SRC)/humber_branch.sv

.PHONY: all run clean
all: run

$(BUILD)/Vhumber_branch: $(RTL) branch_tb.cpp
	mkdir -p $(BUILD)
	verilator --cc --exe --build -Wall -Wno-UNUSEDPARAM --top-module humber_branch \
	    --Mdir $(BUILD) $(RTL) branch_tb.cpp -j 8

# The testbench's exit code (0 = all checks passed) becomes make's result.
run: $(BUILD)/Vhumber_branch
	$(BUILD)/Vhumber_branch

clean:
	rm -rf $(BUILD)
