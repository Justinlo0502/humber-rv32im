// ============================================================================
// decode_tb.cpp : self-checking C++ testbench for src/core/humber_decode.sv
//
// The decoder is purely combinational: set `instr`, call dut.eval(), read the
// outputs. Four kinds of check, each against an independent source of truth:
//
//   1. DIRECTED, one real instruction per mnemonic. The 32-bit words were
//      produced by the GNU assembler (riscv64-unknown-elf-gcc -march=
//      rv32ima_zicsr_zifencei), NOT by our own encoder, so a shared
//      misreading of the spec cannot hide in both the RTL and the test. Every
//      output of the decoder is compared with the expected value.
//   2. DIRECTED ILLEGAL: hand-built encodings that must be rejected (reserved
//      funct3/funct7, WFI, compressed, unused opcodes, ...).
//   3. EXHAUSTIVE over opcode x funct3 x funct7 (and a few rs2 values): the
//      `illegal` flag must equal ref_legal(), a second, separately written
//      legality rule.
//   4. RANDOM words: same legality check, plus the contract
//      "illegal => every side-effect output is 0".
//
// The numbers below MUST mirror the enum order in src/core/humber_pkg.sv.
// Enums there without explicit `=` values are numbered 0,1,2,... in the order
// listed, so reordering the package silently shifts these.
// Exit code is 0 only if every check passed.
// ============================================================================

#include "Vhumber_decode.h"
#include "verilated.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>

// ---- enum values (mirror humber_pkg.sv) ------------------------------------
enum { FMT_R, FMT_I, FMT_S, FMT_B, FMT_U, FMT_J, FMT_ILLEGAL };
enum { ALU_ADD, ALU_SUB, ALU_SLL, ALU_SLT, ALU_SLTU, ALU_XOR, ALU_SRL, ALU_SRA, ALU_OR, ALU_AND };
enum { A_RS1, A_PC, A_ZERO };
enum { B_RS2, B_IMM };
enum { BR_EQ = 0, BR_NE = 1, BR_LT = 4, BR_GE = 5, BR_LTU = 6, BR_GEU = 7 };   // = funct3
enum { MEM_BYTE, MEM_HALF, MEM_WORD };
enum { WB_ALU, WB_MEM, WB_PC4, WB_CSR, WB_MD };
enum { MD_MUL, MD_MULH, MD_MULHSU, MD_MULHU, MD_DIV, MD_DIVU, MD_REM, MD_REMU };   // = funct3
enum { CSR_NONE, CSR_RW, CSR_RS, CSR_RC };
enum { AMO_SWAP, AMO_ADD, AMO_XOR, AMO_AND, AMO_OR, AMO_MIN, AMO_MAX, AMO_MINU, AMO_MAXU };

// ---- bookkeeping -------------------------------------------------------------
static Vhumber_decode dut;
static unsigned long n_checks = 0, n_fails = 0;

static void drive(uint32_t w) { dut.instr = w; dut.eval(); }

static void fail_msg(const char* what, uint32_t w, const char* field,
                     unsigned got, unsigned exp) {
    n_fails++;
    if (n_fails <= 40)
        printf("FAIL [%s] instr=0x%08x %s: got %u expected %u\n", what, w, field, got, exp);
}

// ---- expected outputs for a legal instruction ----------------------------------
// Defaults match "nothing happens": operand A = rs1, B = rs2, word-sized access.
struct Exp {
    unsigned fmt = FMT_I;
    unsigned reg_write = 0, rs1_used = 0, rs2_used = 0;
    unsigned alu_op = ALU_ADD, alu_a_sel = A_RS1, alu_b_sel = B_RS2;
    unsigned is_branch = 0, br_op = BR_EQ, is_jal = 0, is_jalr = 0;
    unsigned mem_read = 0, mem_write = 0, mem_size = MEM_WORD, mem_unsigned = 0;
    unsigned wb_sel = WB_ALU;
    unsigned is_md = 0, md_op = MD_MUL;
    unsigned csr_op = CSR_NONE, csr_use_imm = 0;
    unsigned is_ecall = 0, is_ebreak = 0, is_mret = 0, is_fence = 0, is_fencei = 0;
    unsigned is_lr = 0, is_sc = 0, is_amo = 0, amo_op = AMO_SWAP;
};

// Compare every decoder output with `e`, plus the raw bit-slice outputs.
static void check_legal(const char* name, uint32_t w, const Exp& e) {
    drive(w);
    n_checks++;
#define CMP(f) if ((unsigned)dut.f != (unsigned)e.f) fail_msg(name, w, #f, (unsigned)dut.f, (unsigned)e.f)
    if (dut.illegal) fail_msg(name, w, "illegal", 1, 0);
    CMP(fmt);
    CMP(reg_write); CMP(rs1_used); CMP(rs2_used);
    CMP(alu_op); CMP(is_branch); CMP(is_jal); CMP(is_jalr);
    CMP(mem_read); CMP(mem_write);
    CMP(wb_sel); CMP(is_md); CMP(csr_op);
    CMP(is_ecall); CMP(is_ebreak); CMP(is_mret); CMP(is_fence); CMP(is_fencei);
    CMP(is_lr); CMP(is_sc); CMP(is_amo);
    // Fields below are only meaningful for some instructions, but the RTL drives
    // them to a fixed default otherwise, so compare them always.
    CMP(alu_a_sel); CMP(alu_b_sel); CMP(br_op); CMP(mem_size); CMP(mem_unsigned);
    CMP(md_op); CMP(csr_use_imm); CMP(amo_op);
#undef CMP
    // Pure bit slices of the instruction word.
    if (dut.rs1 != ((w >> 15) & 0x1F))      fail_msg(name, w, "rs1", dut.rs1, (w >> 15) & 0x1F);
    if (dut.rs2 != ((w >> 20) & 0x1F))      fail_msg(name, w, "rs2", dut.rs2, (w >> 20) & 0x1F);
    if (dut.rd  != ((w >> 7)  & 0x1F))      fail_msg(name, w, "rd",  dut.rd,  (w >> 7) & 0x1F);
    if (dut.csr_addr != ((w >> 20) & 0xFFF)) fail_msg(name, w, "csr_addr", dut.csr_addr, (w >> 20) & 0xFFF);
}

// Every output that could change machine state must be 0 for an illegal word.
static bool effects_all_zero() {
    return !(dut.reg_write || dut.is_branch || dut.is_jal || dut.is_jalr ||
             dut.mem_read || dut.mem_write || dut.is_md || dut.csr_op ||
             dut.is_ecall || dut.is_ebreak || dut.is_mret || dut.is_fence ||
             dut.is_fencei || dut.is_lr || dut.is_sc || dut.is_amo ||
             dut.rs1_used || dut.rs2_used);
}

static void check_illegal(const char* name, uint32_t w) {
    drive(w);
    n_checks++;
    if (!dut.illegal)          fail_msg(name, w, "illegal", 0, 1);
    if (!effects_all_zero())   fail_msg(name, w, "side effects not squashed", 1, 0);
}

// ---- expected-value builders, one per instruction class -------------------------
static Exp r_alu(unsigned op) {
    Exp e; e.fmt = FMT_R; e.reg_write = 1; e.rs1_used = 1; e.rs2_used = 1; e.alu_op = op; return e;
}
static Exp i_alu(unsigned op) {
    Exp e; e.fmt = FMT_I; e.reg_write = 1; e.rs1_used = 1; e.alu_b_sel = B_IMM; e.alu_op = op; return e;
}
static Exp load(unsigned size, unsigned uns) {
    Exp e; e.fmt = FMT_I; e.reg_write = 1; e.rs1_used = 1; e.alu_b_sel = B_IMM;
    e.mem_read = 1; e.mem_size = size; e.mem_unsigned = uns; e.wb_sel = WB_MEM; return e;
}
static Exp store(unsigned size) {
    Exp e; e.fmt = FMT_S; e.rs1_used = 1; e.rs2_used = 1; e.alu_b_sel = B_IMM;
    e.mem_write = 1; e.mem_size = size; return e;
}
static Exp branch(unsigned op) {
    Exp e; e.fmt = FMT_B; e.rs1_used = 1; e.rs2_used = 1; e.is_branch = 1;
    e.br_op = op; e.alu_a_sel = A_PC; e.alu_b_sel = B_IMM; return e;
}
static Exp mdu(unsigned op) {
    Exp e; e.fmt = FMT_R; e.reg_write = 1; e.rs1_used = 1; e.rs2_used = 1;
    e.is_md = 1; e.md_op = op; e.wb_sel = WB_MD; return e;
}
static Exp csr_reg(unsigned op) {
    Exp e; e.fmt = FMT_I; e.reg_write = 1; e.rs1_used = 1; e.csr_op = op; e.wb_sel = WB_CSR; return e;
}
static Exp csr_imm(unsigned op) {
    Exp e = csr_reg(op); e.rs1_used = 0; e.csr_use_imm = 1; return e;
}
static Exp atomic_base() {
    Exp e; e.fmt = FMT_R; e.reg_write = 1; e.rs1_used = 1; e.alu_b_sel = B_IMM; e.wb_sel = WB_MEM; return e;
}
static Exp amo(unsigned op) {
    Exp e = atomic_base(); e.rs2_used = 1; e.is_amo = 1; e.mem_read = 1; e.mem_write = 1; e.amo_op = op; return e;
}

// ---- 1. directed: one assembler-produced word per mnemonic ----------------------
static void directed_legal() {
    // U / J / jumps
    { Exp e; e.fmt = FMT_U; e.reg_write = 1; e.alu_a_sel = A_ZERO; e.alu_b_sel = B_IMM; check_legal("lui", 0xabcde2b7, e); }
    { Exp e; e.fmt = FMT_U; e.reg_write = 1; e.alu_a_sel = A_PC;   e.alu_b_sel = B_IMM; check_legal("auipc", 0x12345317, e); }
    { Exp e; e.fmt = FMT_J; e.reg_write = 1; e.is_jal = 1; e.alu_a_sel = A_PC; e.alu_b_sel = B_IMM; e.wb_sel = WB_PC4;
      check_legal("jal", 0x004000ef, e); }
    { Exp e; e.fmt = FMT_I; e.reg_write = 1; e.rs1_used = 1; e.is_jalr = 1; e.alu_b_sel = B_IMM; e.wb_sel = WB_PC4;
      check_legal("jalr", 0xffc18167, e); }
    // branches
    check_legal("beq",  0x00520263, branch(BR_EQ));
    check_legal("bne",  0x00521263, branch(BR_NE));
    check_legal("blt",  0x00524263, branch(BR_LT));
    check_legal("bge",  0x00525263, branch(BR_GE));
    check_legal("bltu", 0x00526263, branch(BR_LTU));
    check_legal("bgeu", 0x00527263, branch(BR_GEU));
    // loads / stores
    check_legal("lb",  0xfff40383, load(MEM_BYTE, 0));
    check_legal("lh",  0x00641383, load(MEM_HALF, 0));
    check_legal("lw",  0x00842383, load(MEM_WORD, 0));
    check_legal("lbu", 0x00144383, load(MEM_BYTE, 1));
    check_legal("lhu", 0x00245383, load(MEM_HALF, 1));
    check_legal("sb",  0xfe950ea3, store(MEM_BYTE));
    check_legal("sh",  0x00951323, store(MEM_HALF));
    check_legal("sw",  0x00952623, store(MEM_WORD));
    // register-immediate ALU
    check_legal("addi",  0xffb60593, i_alu(ALU_ADD));
    check_legal("slti",  0x00762593, i_alu(ALU_SLT));
    check_legal("sltiu", 0xfff63593, i_alu(ALU_SLTU));
    check_legal("xori",  0x0ff64593, i_alu(ALU_XOR));
    check_legal("ori",   0x00f66593, i_alu(ALU_OR));
    check_legal("andi",  0x03f67593, i_alu(ALU_AND));
    check_legal("slli",  0x01f61593, i_alu(ALU_SLL));
    check_legal("srli",  0x00565593, i_alu(ALU_SRL));
    check_legal("srai",  0x40765593, i_alu(ALU_SRA));
    // register-register ALU
    check_legal("add",  0x00f706b3, r_alu(ALU_ADD));
    check_legal("sub",  0x40f706b3, r_alu(ALU_SUB));
    check_legal("sll",  0x00f716b3, r_alu(ALU_SLL));
    check_legal("slt",  0x00f726b3, r_alu(ALU_SLT));
    check_legal("sltu", 0x00f736b3, r_alu(ALU_SLTU));
    check_legal("xor",  0x00f746b3, r_alu(ALU_XOR));
    check_legal("srl",  0x00f756b3, r_alu(ALU_SRL));
    check_legal("sra",  0x40f756b3, r_alu(ALU_SRA));
    check_legal("or",   0x00f766b3, r_alu(ALU_OR));
    check_legal("and",  0x00f776b3, r_alu(ALU_AND));
    // fence / system
    { Exp e; e.is_fence  = 1; check_legal("fence",   0x0ff0000f, e); }
    { Exp e; e.is_fencei = 1; check_legal("fence.i", 0x0000100f, e); }
    { Exp e; e.is_ecall  = 1; check_legal("ecall",   0x00000073, e); }
    { Exp e; e.is_ebreak = 1; check_legal("ebreak",  0x00100073, e); }
    { Exp e; e.is_mret   = 1; check_legal("mret",    0x30200073, e); }
    // Zicsr
    check_legal("csrrw",  0x34089873, csr_reg(CSR_RW));
    check_legal("csrrs",  0x3408a873, csr_reg(CSR_RS));
    check_legal("csrrc",  0x3408b873, csr_reg(CSR_RC));
    check_legal("csrrwi", 0x3402d873, csr_imm(CSR_RW));
    check_legal("csrrsi", 0x3402e873, csr_imm(CSR_RS));
    check_legal("csrrci", 0x3402f873, csr_imm(CSR_RC));
    // M extension
    check_legal("mul",    0x03498933, mdu(MD_MUL));
    check_legal("mulh",   0x03499933, mdu(MD_MULH));
    check_legal("mulhsu", 0x0349a933, mdu(MD_MULHSU));
    check_legal("mulhu",  0x0349b933, mdu(MD_MULHU));
    check_legal("div",    0x0349c933, mdu(MD_DIV));
    check_legal("divu",   0x0349d933, mdu(MD_DIVU));
    check_legal("rem",    0x0349e933, mdu(MD_REM));
    check_legal("remu",   0x0349f933, mdu(MD_REMU));
    // A extension
    { Exp e = atomic_base(); e.is_lr = 1; e.mem_read = 1;                    check_legal("lr.w", 0x100b2aaf, e); }
    { Exp e = atomic_base(); e.is_sc = 1; e.mem_write = 1; e.rs2_used = 1;   check_legal("sc.w", 0x197b2aaf, e); }
    check_legal("amoswap.w", 0x097b2aaf, amo(AMO_SWAP));
    check_legal("amoadd.w",  0x017b2aaf, amo(AMO_ADD));
    check_legal("amoxor.w",  0x217b2aaf, amo(AMO_XOR));
    check_legal("amoand.w",  0x617b2aaf, amo(AMO_AND));
    check_legal("amoor.w",   0x417b2aaf, amo(AMO_OR));
    check_legal("amomin.w",  0x817b2aaf, amo(AMO_MIN));
    check_legal("amomax.w",  0xa17b2aaf, amo(AMO_MAX));
    check_legal("amominu.w", 0xc17b2aaf, amo(AMO_MINU));
    check_legal("amomaxu.w", 0xe17b2aaf, amo(AMO_MAXU));
}

// ---- 2. directed illegal -----------------------------------------------------------
// Pack the generic fields so reserved combinations are easy to read.
static uint32_t enc(uint32_t opc, uint32_t f3, uint32_t f7, uint32_t rd = 3, uint32_t rs1 = 4, uint32_t rs2 = 5) {
    return (f7 << 25) | (rs2 << 20) | (rs1 << 15) | (f3 << 12) | (rd << 7) | opc;
}
static void directed_illegal() {
    check_illegal("all zeros",          0x00000000);
    check_illegal("all ones",           0xFFFFFFFF);
    check_illegal("compressed (low 01)",0x00004501);
    check_illegal("compressed (low 00)",0x00000000 | 0x4500);
    check_illegal("custom-0 opcode",    enc(0x0B, 0, 0));
    check_illegal("custom-1 opcode",    enc(0x2B, 0, 0));
    check_illegal("opcode 1111111",     enc(0x7F, 0, 0));
    check_illegal("OP-V opcode",        enc(0x57, 0, 0));
    for (unsigned f3 : {3u, 6u, 7u}) check_illegal("load reserved funct3",  enc(0x03, f3, 0));
    for (unsigned f3 = 3; f3 < 8; f3++) check_illegal("store reserved funct3", enc(0x23, f3, 0));
    for (unsigned f3 : {2u, 3u})       check_illegal("branch reserved funct3", enc(0x63, f3, 0));
    for (unsigned f3 = 1; f3 < 8; f3++) check_illegal("jalr funct3 != 0",   enc(0x67, f3, 0));
    check_illegal("slli shamt[5]=1",    enc(0x13, 1, 0x01));
    check_illegal("slli funct7=0x20",   enc(0x13, 1, 0x20));
    check_illegal("srli shamt[5]=1",    enc(0x13, 5, 0x01));
    check_illegal("srai shamt[5]=1",    enc(0x13, 5, 0x21));
    check_illegal("srli funct7=0x10",   enc(0x13, 5, 0x10));
    for (unsigned f3 : {1u, 2u, 3u, 4u, 6u, 7u}) check_illegal("op funct7=0x20 reserved f3", enc(0x33, f3, 0x20));
    check_illegal("op funct7=0x02",     enc(0x33, 0, 0x02));
    check_illegal("op funct7=0x21",     enc(0x33, 0, 0x21));
    check_illegal("op funct7=0x41",     enc(0x33, 0, 0x41));
    for (unsigned f3 = 2; f3 < 8; f3++) check_illegal("misc-mem reserved funct3", enc(0x0F, f3, 0));
    check_illegal("system funct3=4",    enc(0x73, 4, 0));
    check_illegal("ecall rd!=0",        0x000000f3);
    check_illegal("ecall rs1!=0",       0x00008073);
    check_illegal("system imm=2",       0x00200073);
    check_illegal("wfi",                0x10500073);
    check_illegal("sret",               0x10200073);
    check_illegal("amo funct3=3",       enc(0x2F, 3, 0x00));
    check_illegal("amo funct3=0",       enc(0x2F, 0, 0x00));
    check_illegal("amo reserved funct5 00101", enc(0x2F, 2, 0x05 << 2));
    check_illegal("amo reserved funct5 01001", enc(0x2F, 2, 0x09 << 2));
    check_illegal("amo reserved funct5 11111", enc(0x2F, 2, 0x1F << 2));
    check_illegal("lr.w rs2 != 0",      enc(0x2F, 2, 0x02 << 2, 3, 4, 5));
}

// ---- 3 & 4. independent legality rule ----------------------------------------------
// Written from the spec as a plain boolean, separately from the RTL's case
// structure. Used by the exhaustive and random sweeps.
static bool ref_legal(uint32_t w) {
    const uint32_t opc = w & 0x7F, f3 = (w >> 12) & 7, f7 = (w >> 25) & 0x7F, f5 = w >> 27;
    const uint32_t rs2 = (w >> 20) & 0x1F;
    if ((opc & 3) != 3) return false;
    switch (opc) {
        case 0x37: case 0x17: case 0x6F: return true;               // LUI AUIPC JAL
        case 0x67: return f3 == 0;                                  // JALR
        case 0x63: return f3 != 2 && f3 != 3;                       // BRANCH
        case 0x03: return f3 == 0 || f3 == 1 || f3 == 2 || f3 == 4 || f3 == 5;   // LOAD
        case 0x23: return f3 <= 2;                                  // STORE
        case 0x13:                                                  // OP-IMM
            if (f3 == 1) return f7 == 0x00;
            if (f3 == 5) return f7 == 0x00 || f7 == 0x20;
            return true;
        case 0x33:                                                  // OP
            if (f7 == 0x00 || f7 == 0x01) return true;
            if (f7 == 0x20) return f3 == 0 || f3 == 5;
            return false;
        case 0x0F: return f3 <= 1;                                  // FENCE, FENCE.I
        case 0x73:                                                  // SYSTEM
            if (f3 == 0) return w == 0x00000073 || w == 0x00100073 || w == 0x30200073;
            return f3 != 4;
        case 0x2F: {                                                // AMO
            if (f3 != 2) return false;
            if (f5 == 0x02) return rs2 == 0;                        // LR.W
            return f5 == 0x03 || f5 == 0x01 || f5 == 0x00 || f5 == 0x04 || f5 == 0x0C ||
                   f5 == 0x08 || f5 == 0x10 || f5 == 0x14 || f5 == 0x18 || f5 == 0x1C;
        }
        default: return false;
    }
}

// Legality must match ref_legal(); an illegal word must have no side effects.
static void check_sweep(const char* name, uint32_t w) {
    drive(w);
    n_checks++;
    const bool want_legal = ref_legal(w);
    if ((!dut.illegal) != want_legal) fail_msg(name, w, "illegal", dut.illegal, !want_legal);
    if (dut.illegal && !effects_all_zero()) fail_msg(name, w, "side effects not squashed", 1, 0);
}

static void exhaustive_sweep() {
    // opcode (7) x funct3 (3) x funct7 (7) = 2^17 combinations, a few register
    // choices for rs2 so ebreak (rs2=1), imm=2 SYSTEM and LR (rs2=0 vs not) are hit.
    static const uint32_t rs2s[] = {0, 1, 2, 5, 31};
    for (uint32_t opc = 0; opc < 128; opc++)
        for (uint32_t f3 = 0; f3 < 8; f3++)
            for (uint32_t f7 = 0; f7 < 128; f7++)
                for (uint32_t rs2 : rs2s)
                    check_sweep("exhaustive", enc(opc, f3, f7, 0, 0, rs2));
}

static uint32_t rand32() {
    return ((uint32_t)rand() << 17) ^ ((uint32_t)rand() << 8) ^ (uint32_t)rand();
}

static void random_sweep(unsigned count) {
    static const uint32_t opcodes[] = {0x37, 0x17, 0x6F, 0x67, 0x63, 0x03, 0x23, 0x13, 0x33, 0x0F, 0x73, 0x2F};
    for (unsigned i = 0; i < count; i++) {
        uint32_t w = rand32();
        // Half of the words get a legal opcode so the funct fields, registers and
        // the fixed SYSTEM words are explored, not just the opcode check.
        if (rand() & 1) w = (w & ~0x7Fu) | opcodes[rand() % (sizeof(opcodes) / sizeof(opcodes[0]))];
        check_sweep("random", w);
    }
}

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);
    srand(1);                       // fixed seed: a failure reproduces

    unsigned long c0 = n_checks, f0 = n_fails;
    directed_legal();
    printf("directed legal   : %6lu checks, %lu failures\n", n_checks - c0, n_fails - f0);

    c0 = n_checks; f0 = n_fails;
    directed_illegal();
    printf("directed illegal : %6lu checks, %lu failures\n", n_checks - c0, n_fails - f0);

    c0 = n_checks; f0 = n_fails;
    exhaustive_sweep();
    printf("exhaustive sweep : %6lu checks, %lu failures\n", n_checks - c0, n_fails - f0);

    c0 = n_checks; f0 = n_fails;
    random_sweep(200000);
    printf("random sweep     : %6lu checks, %lu failures\n", n_checks - c0, n_fails - f0);

    printf("%lu checks, %lu failures\n", n_checks, n_fails);
    printf(n_fails == 0 ? "PASS\n" : "FAIL\n");

    dut.final();
    return n_fails == 0 ? 0 : 1;
}
