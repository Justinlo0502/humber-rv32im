`default_nettype none

// Decodes one 32-bit instruction into pipeline control signals. Purely
// combinational. RV32I + M + Zicsr + Zifencei + A, plus ECALL/EBREAK/MRET.
// Anything else (including WFI and 16-bit encodings) is flagged illegal.
//
// Contract with the rest of the core:
//   - illegal = 1 means every side-effect signal below is forced to 0.
//   - humber_immgen must return 0 for FMT_R (AMOs use b_sel = B_IMM so the
//     ALU computes rs1 + 0).
module humber_decode
    import humber_pkg::*;
(
    input logic [31:0]              instr,

    output instr_fmt_e              fmt,
    output logic                    illegal,        // for immgen

    output logic [4:0]              rs1,
    output logic [4:0]              rs2,
    output logic [4:0]              rd,
    output logic                    rs1_used,       // for hazard detection
    output logic                    rs2_used,
    output logic                    reg_write,

    output alu_op_e                 alu_op,
    output alu_a_sel_e              alu_a_sel,
    output alu_b_sel_e              alu_b_sel,

    output logic                    is_branch,
    output br_op_e                  br_op,
    output logic                    is_jal,
    output logic                    is_jalr,

    output logic                    mem_read,
    output logic                    mem_write,
    output mem_size_e               mem_size,
    output logic                    mem_unsigned,   // zero-extend sub-word loads

    output wb_sel_e                 wb_sel,

    output logic                    is_md,
    output md_op_e                  md_op,

    output csr_op_e                 csr_op,
    output logic                    csr_use_imm,    // zimm in the rs1 field instead of rs1
    output logic [11:0]             csr_addr,

    output logic                    is_ecall,
    output logic                    is_ebreak,
    output logic                    is_mret,
    output logic                    is_fence,
    output logic                    is_fencei,

    output logic                    is_lr,
    output logic                    is_sc,
    output logic                    is_amo,
    output amo_op_e                 amo_op
);

    logic [6:0] opcode;
    logic [2:0] funct3;
    logic [6:0] funct7;
    logic [4:0] funct5;     // AMO operation, the top 5 bits of funct7

    assign opcode   = instr[6:0];
    assign funct3   = instr[14:12];
    assign funct7   = instr[31:25];
    assign funct5   = instr[31:27];

    assign rs1      = instr[19:15];
    assign rs2      = instr[24:20];
    assign rd       = instr[11:7];
    assign csr_addr = instr[31:20];

    // Format only depends on the opcode; it picks the immediate encoding.
    always_comb begin
        case (opcode)
            OPC_OP, OPC_AMO:                            fmt = FMT_R;
            OPC_OP_IMM, OPC_LOAD, OPC_JALR,
            OPC_MISC_MEM, OPC_SYSTEM:                   fmt = FMT_I;
            OPC_STORE:                                  fmt = FMT_S;
            OPC_BRANCH:                                 fmt = FMT_B;
            OPC_LUI, OPC_AUIPC:                         fmt = FMT_U;
            OPC_JAL:                                    fmt = FMT_J;
            default:                                    fmt = FMT_ILLEGAL;
        endcase
    end

    // Control signals. Start from "illegal NOP"; each valid encoding clears
    // illegal and sets what it needs.
    always_comb begin
        illegal         = 1'b1;
        rs1_used        = 1'b0;
        rs2_used        = 1'b0;
        reg_write       = 1'b0;
        alu_op          = ALU_ADD;
        alu_a_sel       = A_RS1;
        alu_b_sel       = B_RS2;
        is_branch       = 1'b0;
        br_op           = BR_EQ;
        is_jal          = 1'b0;
        is_jalr         = 1'b0;
        mem_read        = 1'b0;
        mem_write       = 1'b0;
        mem_size        = MEM_WORD;
        mem_unsigned    = 1'b0;
        wb_sel          = WB_ALU;
        is_md           = 1'b0;
        md_op           = MD_MUL;
        csr_op          = CSR_NONE;
        csr_use_imm     = 1'b0;
        is_ecall        = 1'b0;
        is_ebreak       = 1'b0;
        is_mret         = 1'b0;
        is_fence        = 1'b0;
        is_fencei       = 1'b0;
        is_lr           = 1'b0;
        is_sc           = 1'b0;
        is_amo          = 1'b0;
        amo_op          = AMO_SWAP;

        case (opcode)
            OPC_LUI: begin                              // rd = imm, computed as 0 + imm
                illegal     = 1'b0;
                reg_write   = 1'b1;
                alu_a_sel   = A_ZERO;
                alu_b_sel   = B_IMM;
            end

            OPC_AUIPC: begin                            // rd = pc + imm
                illegal     = 1'b0;
                reg_write   = 1'b1;
                alu_a_sel   = A_PC;
                alu_b_sel   = B_IMM;
            end

            OPC_JAL: begin                              // ALU computes the target pc + imm
                illegal     = 1'b0;
                reg_write   = 1'b1;
                is_jal      = 1'b1;
                alu_a_sel   = A_PC;
                alu_b_sel   = B_IMM;
                wb_sel      = WB_PC4;
            end

            OPC_JALR: begin                             // ALU computes rs1 + imm; the pipeline clears bit 0
                if (funct3 == 3'b000) begin
                    illegal     = 1'b0;
                    reg_write   = 1'b1;
                    rs1_used    = 1'b1;
                    is_jalr     = 1'b1;
                    alu_b_sel   = B_IMM;
                    wb_sel      = WB_PC4;
                end
            end

            OPC_BRANCH: begin                           // ALU computes the target, a comparator decides taken
                rs1_used    = 1'b1;
                rs2_used    = 1'b1;
                is_branch   = 1'b1;
                alu_a_sel   = A_PC;
                alu_b_sel   = B_IMM;
                case (funct3)
                    3'b000: begin illegal = 1'b0; br_op = BR_EQ;  end
                    3'b001: begin illegal = 1'b0; br_op = BR_NE;  end
                    3'b100: begin illegal = 1'b0; br_op = BR_LT;  end
                    3'b101: begin illegal = 1'b0; br_op = BR_GE;  end
                    3'b110: begin illegal = 1'b0; br_op = BR_LTU; end
                    3'b111: begin illegal = 1'b0; br_op = BR_GEU; end
                    default: ;                          // 010, 011 reserved
                endcase
            end

            OPC_LOAD: begin
                rs1_used    = 1'b1;
                reg_write   = 1'b1;
                mem_read    = 1'b1;
                alu_b_sel   = B_IMM;
                wb_sel      = WB_MEM;
                case (funct3)
                    3'b000: begin illegal = 1'b0; mem_size = MEM_BYTE;                       end // LB
                    3'b001: begin illegal = 1'b0; mem_size = MEM_HALF;                       end // LH
                    3'b010: begin illegal = 1'b0; mem_size = MEM_WORD;                       end // LW
                    3'b100: begin illegal = 1'b0; mem_size = MEM_BYTE; mem_unsigned = 1'b1;  end // LBU
                    3'b101: begin illegal = 1'b0; mem_size = MEM_HALF; mem_unsigned = 1'b1;  end // LHU
                    default: ;
                endcase
            end

            OPC_STORE: begin
                rs1_used    = 1'b1;
                rs2_used    = 1'b1;
                mem_write   = 1'b1;
                alu_b_sel   = B_IMM;
                case (funct3)
                    3'b000: begin illegal = 1'b0; mem_size = MEM_BYTE; end // SB
                    3'b001: begin illegal = 1'b0; mem_size = MEM_HALF; end // SH
                    3'b010: begin illegal = 1'b0; mem_size = MEM_WORD; end // SW
                    default: ;
                endcase
            end

            OPC_OP_IMM: begin
                rs1_used    = 1'b1;
                reg_write   = 1'b1;
                alu_b_sel   = B_IMM;
                case (funct3)
                    3'b000: begin illegal = 1'b0; alu_op = ALU_ADD;  end    // ADDI
                    3'b010: begin illegal = 1'b0; alu_op = ALU_SLT;  end    // SLTI
                    3'b011: begin illegal = 1'b0; alu_op = ALU_SLTU; end    // SLTIU
                    3'b100: begin illegal = 1'b0; alu_op = ALU_XOR;  end    // XORI
                    3'b110: begin illegal = 1'b0; alu_op = ALU_OR;   end    // ORI
                    3'b111: begin illegal = 1'b0; alu_op = ALU_AND;  end    // ANDI
                    3'b001: if (funct7 == 7'b0000000) begin                 // SLLI; funct7[0] is shamt[5], must be 0 on RV32
                        illegal = 1'b0; alu_op = ALU_SLL;
                    end
                    3'b101: begin
                        if (funct7 == 7'b0000000) begin illegal = 1'b0; alu_op = ALU_SRL; end   // SRLI
                        if (funct7 == 7'b0100000) begin illegal = 1'b0; alu_op = ALU_SRA; end   // SRAI
                    end
                    default: ;
                endcase
            end

            OPC_OP: begin
                rs1_used    = 1'b1;
                rs2_used    = 1'b1;
                reg_write   = 1'b1;
                case (funct7)
                    7'b0000000: begin
                        illegal = 1'b0;
                        case (funct3)
                            3'b000: alu_op = ALU_ADD;
                            3'b001: alu_op = ALU_SLL;
                            3'b010: alu_op = ALU_SLT;
                            3'b011: alu_op = ALU_SLTU;
                            3'b100: alu_op = ALU_XOR;
                            3'b101: alu_op = ALU_SRL;
                            3'b110: alu_op = ALU_OR;
                            3'b111: alu_op = ALU_AND;
                            default: alu_op = ALU_ADD;
                        endcase
                    end
                    7'b0100000: begin
                        if (funct3 == 3'b000) begin illegal = 1'b0; alu_op = ALU_SUB; end
                        if (funct3 == 3'b101) begin illegal = 1'b0; alu_op = ALU_SRA; end
                    end
                    7'b0000001: begin                   // M extension: all eight funct3 values are valid
                        illegal = 1'b0;
                        is_md   = 1'b1;
                        md_op   = md_op_e'(funct3);
                        wb_sel  = WB_MD;
                    end
                    default: ;
                endcase
            end

            OPC_MISC_MEM: begin                         // fm/rs1/rd are reserved and ignored by FENCE
                case (funct3)
                    3'b000: begin illegal = 1'b0; is_fence  = 1'b1; end
                    3'b001: begin illegal = 1'b0; is_fencei = 1'b1; end
                    default: ;
                endcase
            end

            OPC_SYSTEM: begin
                case (funct3)
                    3'b000: begin                       // ECALL/EBREAK/MRET must match the whole word
                        case (instr)
                            32'h0000_0073: begin illegal = 1'b0; is_ecall  = 1'b1; end
                            32'h0010_0073: begin illegal = 1'b0; is_ebreak = 1'b1; end
                            32'h3020_0073: begin illegal = 1'b0; is_mret   = 1'b1; end
                            default: ;
                        endcase
                    end
                    3'b001, 3'b010, 3'b011,
                    3'b101, 3'b110, 3'b111: begin       // CSRRW/S/C and the immediate forms
                        illegal     = 1'b0;
                        reg_write   = 1'b1;
                        wb_sel      = WB_CSR;
                        csr_op      = csr_op_e'(funct3[1:0]);   // 01 RW, 10 RS, 11 RC
                        csr_use_imm = funct3[2];
                        rs1_used    = ~funct3[2];
                    end
                    default: ;                          // 100 reserved
                endcase
            end

            OPC_AMO: begin
                if (funct3 == 3'b010) begin             // word only on RV32
                    alu_b_sel   = B_IMM;                // immgen gives 0 for FMT_R, so address = rs1
                    rs1_used    = 1'b1;
                    reg_write   = 1'b1;
                    wb_sel      = WB_MEM;
                    case (funct5)
                        5'b00010: if (rs2 == 5'd0) begin                                // LR.W: rs2 must be 0
                            illegal = 1'b0; is_lr = 1'b1; mem_read = 1'b1;
                        end
                        5'b00011: begin                                                 // SC.W
                            illegal = 1'b0; is_sc = 1'b1; mem_write = 1'b1; rs2_used = 1'b1;
                        end
                        5'b00001: begin illegal = 1'b0; amo_op = AMO_SWAP; end
                        5'b00000: begin illegal = 1'b0; amo_op = AMO_ADD;  end
                        5'b00100: begin illegal = 1'b0; amo_op = AMO_XOR;  end
                        5'b01100: begin illegal = 1'b0; amo_op = AMO_AND;  end
                        5'b01000: begin illegal = 1'b0; amo_op = AMO_OR;   end
                        5'b10000: begin illegal = 1'b0; amo_op = AMO_MIN;  end
                        5'b10100: begin illegal = 1'b0; amo_op = AMO_MAX;  end
                        5'b11000: begin illegal = 1'b0; amo_op = AMO_MINU; end
                        5'b11100: begin illegal = 1'b0; amo_op = AMO_MAXU; end
                        default: ;
                    endcase
                    if (!illegal && !is_lr && !is_sc) begin                             // read-modify-write
                        is_amo      = 1'b1;
                        mem_read    = 1'b1;
                        mem_write   = 1'b1;
                        rs2_used    = 1'b1;
                    end
                end
            end

            default: ;
        endcase

        // An invalid encoding must not do anything: drop every side effect.
        if (illegal) begin
            reg_write   = 1'b0;
            is_branch   = 1'b0;
            is_jal      = 1'b0;
            is_jalr     = 1'b0;
            mem_read    = 1'b0;
            mem_write   = 1'b0;
            is_md       = 1'b0;
            csr_op      = CSR_NONE;
            is_ecall    = 1'b0;
            is_ebreak   = 1'b0;
            is_mret     = 1'b0;
            is_fence    = 1'b0;
            is_fencei   = 1'b0;
            is_lr       = 1'b0;
            is_sc       = 1'b0;
            is_amo      = 1'b0;
            rs1_used    = 1'b0;
            rs2_used    = 1'b0;
        end
    end
endmodule

`default_nettype wire
