// Self-checking testbench for src/core/humber_branch.sv (combinational).
// Every op value 0..7 is driven, including the reserved encodings 2 and 3,
// which must give taken = 0. Exit code is 0 only if every check passed.
// Op values mirror br_op_e in src/core/humber_pkg.sv (they are funct3).

#include "Vhumber_branch.h"
#include "verilated.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>

static Vhumber_branch dut;
static unsigned long n_checks = 0, n_fails = 0;

static uint32_t rnd32() {                       // rand() gives only 31 bits
    return ((uint32_t)rand() << 16) ^ (uint32_t)rand() ^ ((uint32_t)rand() << 31);
}

// Reference model, written from the ISA manual's branch definitions.
static bool ref_taken(unsigned op, uint32_t a, uint32_t b) {
    switch (op) {
    case 0:  return a == b;                         // BEQ
    case 1:  return a != b;                         // BNE
    case 4:  return (int32_t)a <  (int32_t)b;       // BLT
    case 5:  return (int32_t)a >= (int32_t)b;       // BGE
    case 6:  return a <  b;                         // BLTU
    case 7:  return a >= b;                         // BGEU
    default: return false;                          // reserved
    }
}

static void check_all_ops(uint32_t a, uint32_t b) {
    for (unsigned op = 0; op < 8; op++) {
        dut.op = op; dut.a = a; dut.b = b; dut.eval();
        n_checks++;
        bool exp = ref_taken(op, a, b);
        if (dut.taken != exp && ++n_fails <= 20)
            printf("FAIL op=%u a=0x%08x b=0x%08x: got %d expected %d\n",
                   op, a, b, (int)dut.taken, (int)exp);
    }
}

static void report(const char* name, unsigned long c0, unsigned long f0) {
    printf("%-14s: %7lu checks, %lu failures\n", name, n_checks - c0, n_fails - f0);
}

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);
    srand(1);                                   // fixed seed: a failure reproduces

    // Every ordered pair of corner values (includes all the equal pairs).
    static const uint32_t c[] = {0x00000000, 0x00000001, 0x00000002, 0x7FFFFFFE,
                                 0x7FFFFFFF, 0x80000000, 0x80000001, 0xFFFFFFFE,
                                 0xFFFFFFFF};
    unsigned long c0 = n_checks, f0 = n_fails;
    for (uint32_t a : c)
        for (uint32_t b : c) check_all_ops(a, b);
    report("corner pairs", c0, f0);

    c0 = n_checks; f0 = n_fails;
    for (int k = 0; k < 100000; k++) check_all_ops(rnd32(), rnd32());
    report("random pairs", c0, f0);

    // Random values almost never collide, so force equal and off-by-one pairs.
    c0 = n_checks; f0 = n_fails;
    for (int k = 0; k < 20000; k++) {
        uint32_t a = rnd32();
        check_all_ops(a, a);
        check_all_ops(a, a + 1);
        check_all_ops(a + 1, a);
    }
    report("equal / +-1", c0, f0);

    printf("%lu checks, %lu failures\n", n_checks, n_fails);
    printf(n_fails == 0 ? "PASS\n" : "FAIL\n");
    dut.final();
    return n_fails == 0 ? 0 : 1;
}
