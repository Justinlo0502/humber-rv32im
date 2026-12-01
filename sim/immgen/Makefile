# Immediate generator unit test. Run from the repo root:
#   make -C sim/immgen        build and run
#   make -C sim/immgen clean
# Needs: source ~/tools/oss-cad-suite/environment
#
# Same flow as sim/decode/Makefile. The top module is a test-only wrapper
# (humber_immgen_tb_top.sv) holding immgen and the decoder. The package
# goes first because both modules use its types.
# -Wno-PINMISSING: the wrapper leaves most decoder outputs unconnected on purpose.
# -Wno-UNUSEDSIGNAL: the decoder has outputs the wrapper never reads.

BUILD := ../../build/immgen
SRC   := ../../src/core

RTL   := $(SRC)/humber_pkg.sv $(SRC)/humber_decode.sv $(SRC)/humber_immgen.sv \
         humber_immgen_tb_top.sv

.PHONY: all run clean
all: run

$(BUILD)/Vhumber_immgen_tb_top: $(RTL) immgen_tb.cpp
	mkdir -p $(BUILD)
	verilator --cc --exe --build -Wall -Wno-PINMISSING -Wno-UNUSEDSIGNAL \
	    --top-module humber_immgen_tb_top \
	    --Mdir $(BUILD) $(RTL) immgen_tb.cpp -j 8

# The testbench's exit code (0 = all checks passed) becomes make's result.
run: $(BUILD)/Vhumber_immgen_tb_top
	$(BUILD)/Vhumber_immgen_tb_top

clean:
	rm -rf $(BUILD)
