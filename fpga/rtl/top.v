// SPDX-License-Identifier: GPL-2.0-only
// Fixed frames with XOR checksum and sequence ID, one outstanding request.
module top #(parameter CLKS_PER_BIT=104, TICK_CYCLES=12000,
             FRAME_TIMEOUT=240000)(
 input wire CLK, RX, BTN_N,
 output wire TX, LEDR_N, LEDG_N,
 output wire [447:0] monitor, output wire monitor_reset
);
 reg [7:0] power_on=0;
 reg button0=0, button1=0;
 always @(posedge CLK) begin
  if(power_on!=255) power_on<=power_on+1;
  button0<=BTN_N; button1<=button0;
 end
 wire reset=(power_on!=255) || !button1;
 assign monitor_reset=reset;
 reg [31:0] timer=0;
 wire tick=(timer==TICK_CYCLES-1);
 always @(posedge CLK) begin
  if(reset || tick) timer<=0; else timer<=timer+1;
 end
 wire rx_valid, tx_busy;
 wire [7:0] rx_data;
 reg tx_send=0;
 reg [7:0] tx_data=0;
 uart_rx #(.CLKS_PER_BIT(CLKS_PER_BIT)) receiver(CLK,reset,RX,rx_valid,rx_data);
 uart_tx #(.CLKS_PER_BIT(CLKS_PER_BIT)) sender(CLK,reset,tx_send,tx_data,TX,tx_busy);
 reg req=0, wr=0;
 reg [7:0] addr=0;
 reg [31:0] wdata=0;
 wire ack, irq, busy, failed;
 wire [7:0] error;
 wire [31:0] rdata;
 wire [1:0] pstate;
 pm_core controller(CLK,reset,tick,req,wr,addr,wdata,ack,error,rdata,irq,pstate,busy,failed,monitor);
 // Visible activity: green heartbeat rate reflects committed state; red is fault.
 // The 12 MHz FPGA clock and physical supply voltage never change.
 reg [23:0] heartbeat=0;
 always @(posedge CLK) if(reset) heartbeat<=0; else heartbeat<=heartbeat+1;
 assign LEDG_N = ~(pstate==0 ? heartbeat[20] : pstate==1 ? heartbeat[21] :
                   pstate==2 ? heartbeat[22] : heartbeat[23]);
 assign LEDR_N = ~failed;
 reg [3:0] pos=0;
 reg [7:0] seq=0, op=0, checksum=0;
 reg [31:0] age=0;
 reg pending=0;
 reg [63:0] reply=0;
 reg [3:0] remaining=0;
 wire [7:0] reply_xor=8'h5a ^ seq ^ error ^ rdata[7:0] ^ rdata[15:8] ^ rdata[23:16] ^ rdata[31:24];
 always @(posedge CLK) begin
  req<=0; tx_send<=0;
  if(reset) begin pos<=0; pending<=0; remaining<=0; age<=0; end
  else begin
   if(pos!=0) begin
    if(age>=FRAME_TIMEOUT-1) begin pos<=0; age<=0; end else age<=age+1;
   end
   if(rx_valid && !pending && remaining==0 && !tx_busy && !tx_send) begin
    age<=0;
    case(pos)
     0:if(rx_data==8'ha5) begin pos<=1; checksum<=rx_data; end
     1:begin seq<=rx_data; checksum<=checksum^rx_data; pos<=2; end
     2:begin op<=rx_data; checksum<=checksum^rx_data; pos<=3; end
     3:begin addr<=rx_data; checksum<=checksum^rx_data; pos<=4; end
     4:begin wdata[7:0]<=rx_data; checksum<=checksum^rx_data; pos<=5; end
     5:begin wdata[15:8]<=rx_data; checksum<=checksum^rx_data; pos<=6; end
     6:begin wdata[23:16]<=rx_data; checksum<=checksum^rx_data; pos<=7; end
     7:begin wdata[31:24]<=rx_data; checksum<=checksum^rx_data; pos<=8; end
     8:begin
      pos<=0;
      if(rx_data!=checksum || op>1) begin
       reply<={8'h5a ^ seq ^ 8'd7,32'b0,8'd7,seq,8'h5a}; remaining<=8;
      end else begin wr<=op[0]; req<=1; pending<=1; end
     end
     default:pos<=0;
    endcase
   end
   if(ack && pending) begin
    pending<=0; remaining<=8; reply<={reply_xor,rdata,error,seq,8'h5a};
   end
   if(remaining!=0 && !tx_busy && !tx_send) begin
    tx_data<=reply[7:0]; reply<=reply>>8; remaining<=remaining-1; tx_send<=1;
   end
  end
 end
endmodule
