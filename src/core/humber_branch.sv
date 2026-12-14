`default_nettype none

module humber_branch 
    import humber_pkg::*;
(
    input   br_op_e  op,
    input   logic   [31:0]  a,
    input   logic   [31:0]  b,

    output  logic   taken
);
/*BR_EQ  = 3'b000,
        BR_NE  = 3'b001,
        BR_LT  = 3'b100,
        BR_GE  = 3'b101,
        BR_LTU = 3'b110,
        BR_GEU = 3'b111
*/
    always_comb begin
        case (op)
            BR_EQ:  taken = (a == b);    
            BR_NE:  taken = (a != b);                 
            BR_LT:  taken = ($signed(a) < $signed(b));
            BR_GE:  taken = ($signed(a) >= $signed(b));
            BR_LTU: taken = (a < b);
            BR_GEU: taken = (a >= b);
            default: taken = 1'b0;      // funct3 010 and 011 are reserved
        endcase
    end
endmodule

`default_nettype wire
