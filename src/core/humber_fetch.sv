module humber_fetch #(parameter logic [31:0] RESET_PC = 32'h8000_0000) (
    input  logic        clk, rst_n,

    input  logic        stall,          // hold the PC: load wait now, hazards later

    input  logic        redirect,       // taken branch/jump now; trap/MRET later too
    input  logic [31:0] redirect_pc,

    output logic [31:0] imem_addr,      // = pc_d, NOT pc_q
    input  logic [31:0] imem_rdata,

    output logic [31:0] pc,             // = pc_q
    output logic [31:0] instr           // = imem_rdata
); 

logic [31:0] pc_d, pc_q;

always_comb begin
    if(!rst_n) pc_d = RESET_PC;
    else if (redirect) pc_d = redirect_pc;
    else if(stall) pc_d = pc_q;
    else pc_d = pc_q + 32'd4;
end

always_ff @ (posedge clk) begin 
    if(!rst_n) pc_q <= RESET_PC;
    else pc_q <= pc_d;
end

assign imem_addr = pc_d;
assign pc = pc_q;
assign instr = imem_rdata;

endmodule
