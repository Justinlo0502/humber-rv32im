// ============================================================================
// fetch_tb.cpp : self-checking C++ testbench for src/core/humber_fetch.sv
//
// The top module is humber_fetch_tb_top.sv: two fetch instances (default
// RESET_PC and RESET_PC = 0x1000) with sync-read memory models where the word
// at address a is a ^ SALT. So instr names the address it came from.
//
// Every cycle, for both instances, the testbench checks against a C++ model of
// the next-PC rule (reset > redirect > stall > +4):
//   before the edge : imem_addr == model pc_d      (the address is pc_d, not pc_q)
//   after the edge  : pc == model pc_q
//                     instr == word(pc)             (pc and instr line up)
// Directed tests also check literal values, so a bug shared by the RTL and the
// model cannot hide. Then a long random run mixes reset, redirect and stall
// and reports how often each priority case was hit.
//
// Exit code is 0 only if every check passed.
// ============================================================================

#include "Vhumber_fetch_tb_top.h"
#include "verilated.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>

static const uint32_t RESET_PC     = 0x80000000u;   // humber_fetch default
static const uint32_t ALT_RESET_PC = 0x00001000u;   // tb_top override
static const uint32_t SALT         = 0xA5A55A5Au;   // same as tb_top

static Vhumber_fetch_tb_top dut;
static unsigned long n_checks = 0, n_fails = 0;
static const char *section = "";

static uint32_t word(uint32_t a) { return a ^ SALT; }

static void check(bool ok, const char *what, uint32_t got, uint32_t exp) {
    n_checks++;
    if (!ok) {
        n_fails++;
        if (n_fails <= 20)
            printf("FAIL [%s] %s: got 0x%08x, expected 0x%08x\n", section, what, got, exp);
    }
}

// ---------------------------------------------------------------------------
// Reference model: one per instance.
// ---------------------------------------------------------------------------
struct Model {
    uint32_t rst_pc;
    uint32_t pc_q = 0;
    bool     known = false;     // false until the first reset edge

    uint32_t next(bool rst_n, bool redirect, uint32_t target, bool stall) const {
        if (!rst_n)   return rst_pc;
        if (redirect) return target;
        if (stall)    return pc_q;
        return pc_q + 4;          // uint32_t wraps like the 32-bit adder
    }
};

static Model m_main{RESET_PC}, m_alt{ALT_RESET_PC};

// Coverage of the next-PC priority cases, counted on every step.
static unsigned long cov_reset = 0, cov_reset_over_redirect = 0, cov_reset_over_stall = 0;
static unsigned long cov_redirect = 0, cov_redirect_over_stall = 0;
static unsigned long cov_stall = 0, cov_step = 0, cov_wrap = 0;

// One clock cycle with the given inputs. Checks both instances.
static void step(bool rst_n, bool stall, bool redirect, uint32_t target) {
    dut.rst_n       = rst_n;
    dut.stall       = stall;
    dut.redirect    = redirect;
    dut.redirect_pc = target;

    dut.clk = 0;
    dut.eval();

    uint32_t d_main = m_main.next(rst_n, redirect, target, stall);
    uint32_t d_alt  = m_alt.next(rst_n, redirect, target, stall);

    // Before the edge: the memory address must be pc_d.
    // Before the first reset the model's pc_q is unknown, so only reset is checkable.
    if (m_main.known || !rst_n) {
        check(dut.imem_addr == d_main, "imem_addr == pc_d", dut.imem_addr, d_main);
        check(dut.alt_imem_addr == d_alt, "alt imem_addr == pc_d", dut.alt_imem_addr, d_alt);
    }

    if (!rst_n) {
        cov_reset++;
        if (redirect) cov_reset_over_redirect++;
        if (stall)    cov_reset_over_stall++;
    } else if (m_main.known) {
        if (redirect) { cov_redirect++; if (stall) cov_redirect_over_stall++; }
        else if (stall) cov_stall++;
        else { cov_step++; if (m_main.pc_q == 0xFFFFFFFCu) cov_wrap++; }
    }

    dut.clk = 1;
    dut.eval();

    if (!rst_n) { m_main.known = true; m_alt.known = true; }
    m_main.pc_q = d_main;
    m_alt.pc_q  = d_alt;

    if (m_main.known) {
        check(dut.pc == m_main.pc_q, "pc", dut.pc, m_main.pc_q);
        check(dut.instr == word(dut.pc), "instr == word(pc)", dut.instr, word(dut.pc));
        check(dut.alt_pc == m_alt.pc_q, "alt pc", dut.alt_pc, m_alt.pc_q);
        check(dut.alt_instr == word(dut.alt_pc), "alt instr == word(pc)", dut.alt_instr,
              word(dut.alt_pc));
    }
}

static void run(int n) { for (int i = 0; i < n; i++) step(true, false, false, 0); }
static void do_reset(int cycles) { for (int i = 0; i < cycles; i++) step(false, false, false, 0); }

// ---------------------------------------------------------------------------
// Directed tests. Each checks literal values as well as the model.
// ---------------------------------------------------------------------------
static void t_reset() {
    section = "reset";
    // Reset must beat redirect and stall: hold all three for several cycles.
    for (int i = 0; i < 4; i++) {
        step(false, true, true, 0xDEADBEE0u);
        check(dut.pc == RESET_PC, "pc held at RESET_PC", dut.pc, RESET_PC);
        check(dut.alt_pc == ALT_RESET_PC, "alt pc held at RESET_PC", dut.alt_pc, ALT_RESET_PC);
    }
    // Last cycle in reset: the word for RESET_PC is already on instr.
    check(dut.instr == word(RESET_PC), "first instr is word(RESET_PC)", dut.instr, word(RESET_PC));
    check(dut.alt_instr == word(ALT_RESET_PC), "alt first instr", dut.alt_instr, word(ALT_RESET_PC));
    // First cycle out of reset moves to RESET_PC + 4, not further.
    run(1);
    check(dut.pc == RESET_PC + 4, "first step after reset", dut.pc, RESET_PC + 4);
    check(dut.instr == word(RESET_PC + 4), "second instr", dut.instr, word(RESET_PC + 4));
}

static void t_sequential() {
    section = "sequential +4";
    do_reset(2);
    for (uint32_t k = 1; k <= 256; k++) {
        run(1);
        check(dut.pc == RESET_PC + 4 * k, "pc = RESET_PC + 4k", dut.pc, RESET_PC + 4 * k);
    }
}

static void t_stall() {
    section = "stall";
    do_reset(1);
    run(3);
    uint32_t held = dut.pc, held_instr = dut.instr;
    for (int i = 0; i < 7; i++) {
        step(true, true, false, 0);
        check(dut.pc == held, "pc held", dut.pc, held);
        check(dut.instr == held_instr, "instr held", dut.instr, held_instr);
    }
    run(1);
    check(dut.pc == held + 4, "resume after stall", dut.pc, held + 4);
    // Stall for exactly one cycle, between steps.
    step(true, true, false, 0);
    check(dut.pc == held + 4, "single-cycle stall", dut.pc, held + 4);
    run(1);
    check(dut.pc == held + 8, "resume after single stall", dut.pc, held + 8);
}

static void t_redirect() {
    section = "redirect";
    do_reset(1);
    run(2);
    const uint32_t t = 0x80001234u & ~3u;
    step(true, false, true, t);
    check(dut.pc == t, "pc = target", dut.pc, t);
    check(dut.instr == word(t), "instr = word(target)", dut.instr, word(t));
    run(1);
    check(dut.pc == t + 4, "continue from target", dut.pc, t + 4);
    // Backward jump.
    step(true, false, true, RESET_PC + 8);
    check(dut.pc == RESET_PC + 8, "backward jump", dut.pc, RESET_PC + 8);
}

static void t_redirect_beats_stall() {
    section = "redirect beats stall";
    do_reset(1);
    run(2);
    const uint32_t t = 0x80004000u;
    step(true, true, true, t);
    check(dut.pc == t, "redirect wins over stall", dut.pc, t);
    check(dut.instr == word(t), "instr from target", dut.instr, word(t));
    step(true, true, false, 0);
    check(dut.pc == t, "then stall holds the target", dut.pc, t);
}

static void t_back_to_back() {
    section = "back-to-back redirects";
    do_reset(1);
    const uint32_t targets[] = {0x80000100u, 0x80000200u, 0x80000040u, 0x80000044u,
                                0x00000000u, 0x7FFFFFFCu, 0x80000000u, 0x12345678u};
    for (uint32_t t : targets) {
        step(true, false, true, t);
        check(dut.pc == t, "pc = target", dut.pc, t);
        check(dut.instr == word(t), "instr = word(target)", dut.instr, word(t));
    }
}

static void t_jump_to_self() {
    section = "jump to self";
    do_reset(1);
    run(5);
    uint32_t here = dut.pc;
    for (int i = 0; i < 5; i++) {
        step(true, false, true, here);       // like "j ." : target is the current pc
        check(dut.pc == here, "pc stays", dut.pc, here);
    }
}

static void t_wrap() {
    section = "wraparound";
    do_reset(1);
    step(true, false, true, 0xFFFFFFF8u);
    const uint32_t exp[] = {0xFFFFFFFCu, 0x00000000u, 0x00000004u};
    for (uint32_t e : exp) {
        run(1);
        check(dut.pc == e, "pc wraps mod 2^32", dut.pc, e);
    }
}

static void t_misaligned_passthrough() {
    section = "misaligned target";
    // Fetch does no masking or checking: alignment is the branch unit's job.
    do_reset(1);
    step(true, false, true, 0x80000002u);
    check(dut.pc == 0x80000002u, "target passed through unmodified", dut.pc, 0x80000002u);
    run(1);
    check(dut.pc == 0x80000006u, "then +4", dut.pc, 0x80000006u);
}

static void t_reset_mid_run() {
    section = "reset mid-run";
    do_reset(1);
    run(10);
    step(true, false, true, 0x80009000u);
    step(false, true, true, 0x80009100u);   // one-cycle reset with redirect + stall active
    check(dut.pc == RESET_PC, "pc back to RESET_PC", dut.pc, RESET_PC);
    check(dut.instr == word(RESET_PC), "instr from RESET_PC", dut.instr, word(RESET_PC));
    run(1);
    check(dut.pc == RESET_PC + 4, "restart from RESET_PC", dut.pc, RESET_PC + 4);
}

// ---------------------------------------------------------------------------
// Random run: model checks every cycle.
// ---------------------------------------------------------------------------
static uint32_t rnd32() { return ((uint32_t)rand() << 16) ^ (uint32_t)rand(); }

static void t_random(unsigned long cycles) {
    section = "random";
    do_reset(1);
    for (unsigned long i = 0; i < cycles; i++) {
        bool rst_n    = (rand() % 100) != 0;    // ~1% reset
        bool redirect = (rand() % 10) == 0;     // ~10% redirect
        bool stall    = (rand() % 10) < 3;      // ~30% stall
        uint32_t t;
        switch (rand() % 4) {                   // targets: random, near pc, top of memory, self
            case 0:  t = rnd32() & ~3u; break;
            case 1:  t = m_main.pc_q + ((rand() % 64) - 32) * 4; break;
            case 2:  t = 0xFFFFFFF0u + (rand() % 4) * 4; break;
            default: t = m_main.pc_q; break;
        }
        step(rst_n, stall, redirect, t);
    }
}

int main(int argc, char **argv) {
    Verilated::commandArgs(argc, argv);
    srand(1);

    t_reset();
    t_sequential();
    t_stall();
    t_redirect();
    t_redirect_beats_stall();
    t_back_to_back();
    t_jump_to_self();
    t_wrap();
    t_misaligned_passthrough();
    t_reset_mid_run();
    t_random(200000);

    dut.final();

    printf("\nnext-PC case coverage (all tests, both instances share stimulus):\n");
    printf("  reset                 %8lu  (over redirect %lu, over stall %lu)\n",
           cov_reset, cov_reset_over_redirect, cov_reset_over_stall);
    printf("  redirect              %8lu  (with stall active %lu)\n",
           cov_redirect, cov_redirect_over_stall);
    printf("  stall                 %8lu\n", cov_stall);
    printf("  +4                    %8lu  (wrap at 0xFFFFFFFC %lu)\n", cov_step, cov_wrap);

    printf("\n%lu checks, %lu failures -> %s\n", n_checks, n_fails, n_fails ? "FAIL" : "PASS");
    return n_fails ? 1 : 0;
}
