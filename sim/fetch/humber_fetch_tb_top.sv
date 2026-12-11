`default_nettype none

// Test-only wrapper for sim/fetch. Not part of the core.
//
// Holds two humber_fetch instances driven by the same stimulus:
//   u_fetch     : default RESET_PC (checks the default value)
//   u_fetch_alt : RESET_PC overridden (checks the parameter is really used)
//
// Each has its own instruction-memory model with a synchronous read, like an
// M10K: the address is registered at the clock edge and the word comes out
// after it. There is no array: the word at address a is imem_word(a), a
// one-to-one function of the full address, so every instr value names the
// exact address it was read from and the testbench can check
// instr == imem_word(pc) on every cycle. The model has no reset, like the
// real memory.
module humber_fetch_tb_top (
    input  logic        clk,
    input  logic        rst_n,
    input  logic        stall,
    input  logic        redirect,
    input  logic [31:0] redirect_pc,

    output logic [31:0] imem_addr,
    output logic [31:0] pc,
    output logic [31:0] instr,

    output logic [31:0] alt_imem_addr,
    output logic [31:0] alt_pc,
    output logic [31:0] alt_instr
);

    localparam logic [31:0] ALT_RESET_PC = 32'h0000_1000;
    localparam logic [31:0] SALT         = 32'hA5A5_5A5A;   // keep in sync with fetch_tb.cpp

    function automatic logic [31:0] imem_word(input logic [31:0] a);
        return a ^ SALT;
    endfunction

    logic [31:0] imem_rdata_q, alt_imem_rdata_q;

    always_ff @(posedge clk) begin
        imem_rdata_q     <= imem_word(imem_addr);
        alt_imem_rdata_q <= imem_word(alt_imem_addr);
    end

    humber_fetch u_fetch (
        .clk         (clk),
        .rst_n       (rst_n),
        .stall       (stall),
        .redirect    (redirect),
        .redirect_pc (redirect_pc),
        .imem_addr   (imem_addr),
        .imem_rdata  (imem_rdata_q),
        .pc          (pc),
        .instr       (instr)
    );

    humber_fetch #(.RESET_PC(ALT_RESET_PC)) u_fetch_alt (
        .clk         (clk),
        .rst_n       (rst_n),
        .stall       (stall),
        .redirect    (redirect),
        .redirect_pc (redirect_pc),
        .imem_addr   (alt_imem_addr),
        .imem_rdata  (alt_imem_rdata_q),
        .pc          (alt_pc),
        .instr       (alt_instr)
    );

endmodule

`default_nettype wire
