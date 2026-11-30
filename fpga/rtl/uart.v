// SPDX-License-Identifier: GPL-2.0-only
// 8-N-1 UART. RX is double-synchronized; start/stop bits are checked.
module uart_rx #(parameter CLKS_PER_BIT=104)(
 input wire clk, reset, rx,
 output reg valid,
 output reg [7:0] data
);
 reg sync0=1, sync1=1;
 reg [15:0] count=0;
 reg [1:0] state=0;
 reg [2:0] bitno=0;
 reg [7:0] shift=0;
 always @(posedge clk) begin
  sync0<=rx; sync1<=sync0; valid<=0;
  if(reset) begin state<=0; count<=0; sync0<=1; sync1<=1; end
  else case(state)
   0:if(!sync1) begin count<=CLKS_PER_BIT/2-1; state<=1; end
   1:if(count!=0) count<=count-1;
     else if(!sync1) begin state<=2; count<=CLKS_PER_BIT-1; bitno<=0; end
     else state<=0;
   2:if(count!=0) count<=count-1;
     else begin
      shift[bitno]<=sync1; count<=CLKS_PER_BIT-1;
      if(bitno==7) state<=3; else bitno<=bitno+1;
     end
   3:if(count!=0) count<=count-1;
     else begin state<=0; if(sync1) begin data<=shift; valid<=1; end end
  endcase
 end
endmodule

module uart_tx #(parameter CLKS_PER_BIT=104)(
 input wire clk, reset, send,
 input wire [7:0] data,
 output wire tx,
 output reg busy=0
);
 reg [9:0] shift=10'h3ff;
 reg [15:0] count=0;
 reg [3:0] bitno=0;
 assign tx=busy ? shift[0] : 1'b1;
 always @(posedge clk) begin
  if(reset) begin busy<=0; shift<=10'h3ff; count<=0; end
  else if(!busy) begin
   if(send) begin shift<={1'b1,data,1'b0}; busy<=1; count<=CLKS_PER_BIT-1; bitno<=0; end
  end else if(count!=0) count<=count-1;
  else if(bitno==9) busy<=0;
  else begin shift<={1'b1,shift[9:1]}; bitno<=bitno+1; count<=CLKS_PER_BIT-1; end
 end
endmodule
