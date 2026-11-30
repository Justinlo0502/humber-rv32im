# Decoder unit test. Run from the repo root:
#   make -C sim/decode        build and run
#   make -C sim/decode clean
# Needs: source ~/tools/oss-cad-suite/environment
#
# Same flow as sim/alu/Makefile: Verilator translates the SystemVerilog to C++
# (class Vhumber_decode), then compiles it together with decode_tb.cpp.
# The package goes first because the decoder uses its types.

BUILD := ../../build/decode
SRC   := ../../src/core

RTL   := $(SRC)/humber_pkg.sv $(SRC)/humber_decode.sv

.PHONY: all run clean
all: run

$(BUILD)/Vhumber_decode: $(RTL) decode_tb.cpp
	mkdir -p $(BUILD)
	verilator --cc --exe --build -Wall --top-module humber_decode \
	    --Mdir $(BUILD) $(RTL) decode_tb.cpp -j 8

# The testbench's exit code (0 = all checks passed) becomes make's result.
run: $(BUILD)/Vhumber_decode
	$(BUILD)/Vhumber_decode

clean:
	rm -rf $(BUILD)
