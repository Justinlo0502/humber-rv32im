`default_nettype none

// Immediate generator: rebuilds the 32-bit immediate from the scattered bits
// of an instruction. Purely combinational.
//
// The format comes from humber_decode (fmt); this module only does the bit
// shuffling. Bit numbers below are from the RV32I instruction-format
// diagrams in the unprivileged ISA manual (the imm[..] labels there).
//
// Contract with humber_decode:
//   - FMT_R returns 0, because AMOs use b_sel = B_IMM and the ALU must
//     compute rs1 + 0.
//   - FMT_ILLEGAL returns 0 so a bad instruction cannot leak a value.
//
// Every format except U sign-extends from instr[31], so the sign bit is
// always the same wire. That is deliberate: it keeps the sign path short.

/*
Takes the FMT from the instruction (I, S, B, U, J (R not needed))
decodes imm based on what format it is

imm
it's a data signal that directly sends to the ALU as a constant (not need to
waste cycles retrieving from the register)
*/
module humber_immgen
    import humber_pkg::*;
(
    input  logic [31:0] instr,
    input  instr_fmt_e  fmt,

    output logic [31:0] imm
);

    always_comb begin
        case (fmt)
            // I: imm[11:0] = instr[31:20]. Loads, JALR, OP-IMM, and the CSR
            // address field of SYSTEM.
            FMT_I:   imm = {{20{instr[31]}}, instr[31:20]};

            // S: the 12 bits are split so rs2 and rs1 stay in the same place
            // as in other formats: imm[11:5] = instr[31:25], imm[4:0] = instr[11:7].
            FMT_S:   imm = {{20{instr[31]}}, instr[31:25], instr[11:7]};

            // B: a 13-bit even offset (bit 0 is always 0, so it is not
            // stored). imm[12]=instr[31], imm[11]=instr[7],
            // imm[10:5]=instr[30:25], imm[4:1]=instr[11:8].
            FMT_B:   imm = {{19{instr[31]}}, instr[31], instr[7],
                            instr[30:25], instr[11:8], 1'b0};

            // U: the top 20 bits go straight to imm[31:12], low 12 bits are
            // zero. LUI uses it as is; AUIPC adds it to the PC.
            FMT_U:   imm = {instr[31:12], 12'b0};

            // J: a 21-bit even offset. imm[20]=instr[31], imm[19:12]=instr[19:12],
            // imm[11]=instr[20], imm[10:1]=instr[30:21], imm[0]=0.
            FMT_J:   imm = {{11{instr[31]}}, instr[31], instr[19:12],
                            instr[20], instr[30:21], 1'b0};

            // FMT_R and FMT_ILLEGAL: no immediate.
            default: imm = '0;
        endcase
    end

endmodule

`default_nettype wire
