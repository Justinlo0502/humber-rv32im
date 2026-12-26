`default_nettype none

package humber_pkg;

    typedef enum logic [3:0] {
        ALU_ADD,
        ALU_SUB,
        ALU_SLL,
        ALU_SLT,
        ALU_SLTU,
        ALU_XOR,
        ALU_SRL,
        ALU_SRA,
        ALU_OR,
        ALU_AND
    } alu_op_e;

    // RV32I base opcodes (instr[6:0]), from the unprivileged ISA manual's opcode map
    // Most modules that import this package use only some of these (or none), so
    // lint with -Wall would report the rest as unused. Waived for this block only.
    /* verilator lint_off UNUSEDPARAM */
    localparam logic [6:0] OPC_LOAD     = 7'b0000011;
    localparam logic [6:0] OPC_MISC_MEM = 7'b0001111;   // FENCE
    localparam logic [6:0] OPC_OP_IMM   = 7'b0010011;
    localparam logic [6:0] OPC_AUIPC    = 7'b0010111;
    localparam logic [6:0] OPC_STORE    = 7'b0100011;
    localparam logic [6:0] OPC_AMO      = 7'b0101111;   // A extension: LR, SC, AMO*
    localparam logic [6:0] OPC_OP       = 7'b0110011;
    localparam logic [6:0] OPC_LUI      = 7'b0110111;
    localparam logic [6:0] OPC_BRANCH   = 7'b1100011;
    localparam logic [6:0] OPC_JALR     = 7'b1100111;
    localparam logic [6:0] OPC_JAL      = 7'b1101111;
    localparam logic [6:0] OPC_SYSTEM   = 7'b1110011;   // ECALL, EBREAK, CSR*
    /* verilator lint_on UNUSEDPARAM */

    // instruction format: selects the immediate encoding
    typedef enum logic [2:0] {
        FMT_R,
        FMT_I,
        FMT_S,
        FMT_B,
        FMT_U,
        FMT_J,
        FMT_ILLEGAL
    } instr_fmt_e;

    // ALU operand A: rs1, the PC (AUIPC, JAL, branch target), or zero (LUI)
    typedef enum logic [1:0] {
        A_RS1,
        A_PC,
        A_ZERO
    } alu_a_sel_e;

    // ALU operand B: rs2 or the immediate
    typedef enum logic {
        B_RS2,
        B_IMM
    } alu_b_sel_e;

    // branch compare, values match funct3 (BRANCH encodings 010 and 011 are unused)
    typedef enum logic [2:0] {
        BR_EQ  = 3'b000,
        BR_NE  = 3'b001,
        BR_LT  = 3'b100,
        BR_GE  = 3'b101,
        BR_LTU = 3'b110,
        BR_GEU = 3'b111
    } br_op_e;

    typedef enum logic [1:0] {
        MEM_BYTE,
        MEM_HALF,
        MEM_WORD
    } mem_size_e;

    // what gets written to rd
    typedef enum logic [2:0] {
        WB_ALU,
        WB_MEM,     // load data; for LR/SC/AMO, what the cache returns
        WB_PC4,     // link address for JAL/JALR
        WB_CSR,     // old CSR value
        WB_MD       // multiply/divide result
    } wb_sel_e;

    // M extension, values match funct3
    typedef enum logic [2:0] {
        MD_MUL    = 3'b000,
        MD_MULH   = 3'b001,
        MD_MULHSU = 3'b010,
        MD_MULHU  = 3'b011,
        MD_DIV    = 3'b100,
        MD_DIVU   = 3'b101,
        MD_REM    = 3'b110,
        MD_REMU   = 3'b111
    } md_op_e;

    typedef enum logic [1:0] {
        CSR_NONE,
        CSR_RW,
        CSR_RS,
        CSR_RC
    } csr_op_e;

    // A extension read-modify-write operation (LR and SC are flagged separately)
    typedef enum logic [3:0] {
        AMO_SWAP,
        AMO_ADD,
        AMO_XOR,
        AMO_AND,
        AMO_OR,
        AMO_MIN,
        AMO_MAX,
        AMO_MINU,
        AMO_MAXU
    } amo_op_e;

endpackage

`default_nettype wire
