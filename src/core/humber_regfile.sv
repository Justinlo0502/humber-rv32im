`default_nettype none

module humber_regfile(
    /* ---------------------------------- INPUT --------------------------------- */
    input logic         clk,
    input logic         we,
    input logic [4:0]   rs1_addr,
    input logic [4:0]   rs2_addr,
    input logic [4:0]   rd_addr,
    input logic [31:0]  rd_data,

    /* --------------------------------- OUTPUT --------------------------------- */
    output logic [31:0] rs1_data,
    output logic [31:0] rs2_data
);

    logic [31:0] regs_q [32];

    /* -------------------------------------------------------------------------- */
    /*                                 WRITE PORT                                 */
    /* -------------------------------------------------------------------------- */
    // one write per clock ege, never to x0
    always_ff @ (posedge clk) begin
        if (we && rd_addr != 5'd0) begin
            regs_q[rd_addr] <= rd_data;
        end
    end

    /* -------------------------------------------------------------------------- */
    /*                                  READ PORT                                 */
    /* -------------------------------------------------------------------------- */
    // Combinational -> x0 is forced to 0
    always_comb begin
        rs1_data = (rs1_addr == 5'd0) ? 32'd0 : regs_q[rs1_addr];
        rs2_data = (rs2_addr == 5'd0) ? 32'd0 : regs_q[rs2_addr];
    end

endmodule
