`default_nettype none

// Test-only wrapper for sim/immgen. Not part of the core.
// It holds one humber_immgen and one humber_decode so the testbench can:
//   use_decode = 0 : drive fmt directly (unit test of immgen alone, any fmt)
//   use_decode = 1 : take fmt from the real decoder (checks the contract
//                    between the two modules on real instruction words)
module humber_immgen_tb_top
    import humber_pkg::*;
(
    input  logic [31:0] instr,
    input  instr_fmt_e  fmt_in,
    input  logic        use_decode,

    output logic [31:0] imm,
    output instr_fmt_e  dec_fmt,
    output logic        dec_illegal
);

    instr_fmt_e fmt_sel;
    assign fmt_sel = use_decode ? dec_fmt : fmt_in;

    humber_immgen u_immgen (.instr(instr), .fmt(fmt_sel), .imm(imm));

    // Decode outputs the testbench does not look at are left unconnected.
    // The lint tool warns about those, so the Makefile waives PINMISSING.
    humber_decode u_decode (.instr(instr), .fmt(dec_fmt), .illegal(dec_illegal));

endmodule

`default_nettype wire
