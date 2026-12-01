// ============================================================================
// immgen_tb.cpp : self-checking C++ testbench for src/core/humber_immgen.sv
//
// Combinational DUT: set inputs, call eval(), read imm. Four kinds of check:
//
//   1. DIRECTED, words from the GNU assembler (riscv-none-elf-gcc, -march=
//      rv32ima_zicsr_zifencei) with the immediate I asked for, so a spec
//      misreading shared by RTL and a hand-written encoder cannot hide.
//      Run through the real decoder (use_decode = 1) as well as with fmt
//      forced, so the decode -> immgen contract is checked on real words.
//   2. ROUND TRIP, per format: pick an immediate, encode it into an
//      instruction with enc_*() below (written from the spec's field
//      diagrams, the inverse direction of the RTL), and require the DUT to
//      give the immediate back. I, S: all 4096 values. B: all 4096 even
//      offsets. J: every single-bit and boundary value plus random. U: random.
//      Bits that are NOT part of the immediate are filled with random junk, so
//      a DUT that reads the wrong bits, or picks up opcode/register bits, fails.
//   3. NO-IMMEDIATE formats: FMT_R and FMT_ILLEGAL must return 0 for any
//      instruction word (AMOs depend on this).
//   4. RANDOM words through the decoder: every legal word of an I/S/B/U/J
//      opcode matches the reference ref_imm(); R-format words give 0; the
//      low bit of B and J immediates is always 0.
// Exit code is 0 only if every check passed.
//
// FMT_* values mirror the enum order in src/core/humber_pkg.sv (0,1,2,...).
// ============================================================================

#include "Vhumber_immgen_tb_top.h"
#include "verilated.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>

enum { FMT_R, FMT_I, FMT_S, FMT_B, FMT_U, FMT_J, FMT_ILLEGAL };

static Vhumber_immgen_tb_top dut;
static unsigned long n_checks = 0, n_fails = 0;

static uint32_t rnd32() {                       // rand() gives only 31 bits
    return ((uint32_t)rand() << 16) ^ (uint32_t)rand() ^ ((uint32_t)rand() << 31);
}

static uint32_t sext(uint32_t v, int bits) {    // sign-extend the low `bits` bits
    uint32_t m = 1u << (bits - 1);
    v &= (bits == 32) ? 0xFFFFFFFFu : ((1u << bits) - 1);
    return (v ^ m) - m;
}

// ---- reference encoders (spec field diagrams, immediate -> instruction) -----
// `junk` supplies the bits that do not belong to the immediate. Each encoder
// keeps only the junk outside its immediate fields.
static uint32_t enc_i(uint32_t imm, uint32_t junk) {
    return (junk & 0x000FFFFF) | ((imm & 0xFFF) << 20);
}
static uint32_t enc_s(uint32_t imm, uint32_t junk) {
    return (junk & 0x01FFF07F) | (((imm >> 5) & 0x7F) << 25) | ((imm & 0x1F) << 7);
}
static uint32_t enc_b(uint32_t imm, uint32_t junk) {    // imm bit 0 is not encoded
    return (junk & 0x01FFF07F)
         | (((imm >> 12) & 1) << 31) | (((imm >> 5) & 0x3F) << 25)
         | (((imm >> 1) & 0xF) << 8) | (((imm >> 11) & 1) << 7);
}
static uint32_t enc_u(uint32_t imm, uint32_t junk) {
    return (junk & 0x00000FFF) | (imm & 0xFFFFF000);
}
static uint32_t enc_j(uint32_t imm, uint32_t junk) {    // imm bit 0 is not encoded
    return (junk & 0x00000FFF)
         | (((imm >> 20) & 1) << 31) | (((imm >> 1) & 0x3FF) << 21)
         | (((imm >> 11) & 1) << 20) | (((imm >> 12) & 0xFF) << 12);
}

// ---- reference: instruction word + format -> immediate -----------------------
// Written separately from the RTL, from the encoders' inverse (field by field).
static uint32_t ref_imm(uint32_t w, unsigned fmt) {
    switch (fmt) {
    case FMT_I: return sext(w >> 20, 12);
    case FMT_S: return sext(((w >> 25) << 5) | ((w >> 7) & 0x1F), 12);
    case FMT_B: return sext((((w >> 31) & 1) << 12) | (((w >> 7) & 1) << 11) |
                            (((w >> 25) & 0x3F) << 5) | (((w >> 8) & 0xF) << 1), 13);
    case FMT_U: return w & 0xFFFFF000;
    case FMT_J: return sext((((w >> 31) & 1) << 20) | (((w >> 12) & 0xFF) << 12) |
                            (((w >> 20) & 1) << 11) | (((w >> 21) & 0x3FF) << 1), 21);
    default:    return 0;
    }
}

// ---- driving and checking ------------------------------------------------------
static void drive_fmt(uint32_t w, unsigned fmt) {
    dut.instr = w; dut.fmt_in = fmt; dut.use_decode = 0; dut.eval();
}
static void drive_dec(uint32_t w) {
    dut.instr = w; dut.fmt_in = FMT_ILLEGAL; dut.use_decode = 1; dut.eval();
}

static void fail_msg(const char* what, uint32_t w, unsigned fmt, uint32_t got, uint32_t exp) {
    n_fails++;
    if (n_fails <= 40)
        printf("FAIL [%s] instr=0x%08x fmt=%u: imm got 0x%08x expected 0x%08x\n",
               what, w, fmt, got, exp);
}

static void check_fmt(const char* what, uint32_t w, unsigned fmt, uint32_t exp) {
    drive_fmt(w, fmt);
    n_checks++;
    if (dut.imm != exp) fail_msg(what, w, fmt, dut.imm, exp);
}

// Real instruction word: decoder picks fmt; expect decoder fmt and imm.
static void check_dec(const char* what, uint32_t w, unsigned fmt, uint32_t exp) {
    drive_dec(w);
    n_checks += 2;
    if (dut.dec_fmt != fmt) fail_msg(what, w, dut.dec_fmt, dut.dec_fmt, fmt);
    if (dut.imm != exp)     fail_msg(what, w, dut.dec_fmt, dut.imm, exp);
}

// ---- 1. directed (assembler-produced words) -------------------------------------
static void directed() {
    // word, fmt, expected immediate (the value written in the assembly source)
    struct T { const char* asmtxt; uint32_t w; unsigned fmt; uint32_t imm; };
    static const T t[] = {
        {"addi x1,x2,-2048",     0x80010093, FMT_I, 0xFFFFF800},
        {"addi x1,x2,2047",      0x7ff10093, FMT_I, 0x000007FF},
        {"lw x3,-4(x4)",         0xffc22183, FMT_I, 0xFFFFFFFC},
        {"jalr x1,-1(x2)",       0xfff100e7, FMT_I, 0xFFFFFFFF},
        {"csrrwi x1,mstatus,5",  0x3002d0f3, FMT_I, 0x00000300},   // CSR address
        {"sw x5,-2048(x6)",      0x80532023, FMT_S, 0xFFFFF800},
        {"sw x5,2047(x6)",       0x7e532fa3, FMT_S, 0x000007FF},
        {"sw x5,36(x6)",         0x02532223, FMT_S, 0x00000024},
        {"beq x1,x2,.+0",        0x00208063, FMT_B, 0x00000000},
        {"beq x1,x2,.+4094",     0x7e208fe3, FMT_B, 0x00000FFE},
        {"beq x1,x2,.-4096",     0x80208063, FMT_B, 0xFFFFF000},
        {"bne x1,x2,.+8",        0x00209463, FMT_B, 0x00000008},
        {"lui x1,0xfffff",       0xfffff0b7, FMT_U, 0xFFFFF000},
        {"lui x1,0x12345",       0x123450b7, FMT_U, 0x12345000},
        {"auipc x1,0x80000",     0x80000097, FMT_U, 0x80000000},
        {"jal x1,.+1048574",     0x7ffff0ef, FMT_J, 0x000FFFFE},
        {"jal x1,.-1048576",     0x800000ef, FMT_J, 0xFFF00000},
        {"jal x1,.+2048",        0x001000ef, FMT_J, 0x00000800},
        {"jal x1,.-2",           0xfffff0ef, FMT_J, 0xFFFFFFFE},
    };
    for (const T& x : t) {
        check_dec(x.asmtxt, x.w, x.fmt, x.imm);     // through the decoder
        check_fmt(x.asmtxt, x.w, x.fmt, x.imm);     // fmt forced
    }
    // R-format and AMO words must give 0 through the decoder (AMO contract).
    static const uint32_t r[] = {
        0x002081b3,     // add x3,x1,x2
        0x0e20a1af,     // amoswap.w.aqrl x3,x2,(x1)
        0x1000a1af,     // lr.w x3,(x1)
        0x1820a1af,     // sc.w x3,x2,(x1)
    };
    for (uint32_t w : r) check_dec("R/AMO", w, FMT_R, 0);
}

// ---- 2. round trip --------------------------------------------------------------
static void round_trip() {
    for (uint32_t i = 0; i < 4096; i++) {           // I and S: every 12-bit value
        uint32_t imm = sext(i, 12);
        check_fmt("rt I", enc_i(i, rnd32()), FMT_I, imm);
        check_fmt("rt S", enc_s(i, rnd32()), FMT_S, imm);
    }
    for (uint32_t i = 0; i < 4096; i++) {           // B: every even 13-bit offset
        uint32_t off = i << 1;
        check_fmt("rt B", enc_b(off, rnd32()), FMT_B, sext(off, 13));
    }
    for (int bit = 0; bit < 21; bit++) {            // J: one bit set, and all ones
        uint32_t v = 1u << bit;
        check_fmt("rt J bit", enc_j(v, rnd32()), FMT_J, sext(v & ~1u, 21));
        check_fmt("rt J ~bit", enc_j(~v, rnd32()), FMT_J, sext(~v & ~1u, 21));
    }
    for (int k = 0; k < 20000; k++) {               // J and U: random
        uint32_t v = rnd32();
        check_fmt("rt J", enc_j(v, rnd32()), FMT_J, sext(v & ~1u, 21));
        check_fmt("rt U", enc_u(v, rnd32()), FMT_U, v & 0xFFFFF000);
    }
}

// ---- 3. formats with no immediate -----------------------------------------------
static void no_immediate() {
    for (int k = 0; k < 20000; k++) {
        uint32_t w = rnd32();
        check_fmt("FMT_R", w, FMT_R, 0);
        check_fmt("FMT_ILLEGAL", w, FMT_ILLEGAL, 0);
    }
    // fmt encodings outside the enum (3'b111) must also give 0 (default branch)
    for (int k = 0; k < 1000; k++) check_fmt("fmt=7", rnd32(), 7, 0);
}

// ---- 4. random words through the decoder ---------------------------------------
static void random_words() {
    for (int k = 0; k < 200000; k++) {
        uint32_t w = rnd32();
        drive_dec(w);
        n_checks++;
        unsigned f = dut.dec_fmt;
        uint32_t exp = ref_imm(w, f);
        if (dut.imm != exp) fail_msg("random", w, f, dut.imm, exp);
        n_checks++;
        if ((f == FMT_B || f == FMT_J) && (dut.imm & 1)) fail_msg("odd B/J", w, f, dut.imm, 0);
        n_checks++;
        if (f == FMT_U && (dut.imm & 0xFFF)) fail_msg("U low bits", w, f, dut.imm, 0);
    }
}

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);
    srand(1);                       // fixed seed: a failure reproduces

    unsigned long c0 = n_checks, f0 = n_fails;
    directed();
    printf("directed (asm)   : %6lu checks, %lu failures\n", n_checks - c0, n_fails - f0);
    c0 = n_checks; f0 = n_fails;
    round_trip();
    printf("round trip       : %6lu checks, %lu failures\n", n_checks - c0, n_fails - f0);
    c0 = n_checks; f0 = n_fails;
    no_immediate();
    printf("no-immediate fmts: %6lu checks, %lu failures\n", n_checks - c0, n_fails - f0);
    c0 = n_checks; f0 = n_fails;
    random_words();
    printf("random words     : %6lu checks, %lu failures\n", n_checks - c0, n_fails - f0);

    printf("%lu checks, %lu failures\n", n_checks, n_fails);
    printf(n_fails == 0 ? "PASS\n" : "FAIL\n");
    dut.final();
    return n_fails == 0 ? 0 : 1;
}
