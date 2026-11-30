`timescale 1ns/1ps
module tb_uart;
 localparam CPB=8;
 reg clk=0, rx=1, btn=1;
 wire tx, red, green;
 top #(.CLKS_PER_BIT(CPB),.TICK_CYCLES(100),.FRAME_TIMEOUT(2000)) dut(clk,rx,btn,tx,red,green,,);
 always #5 clk=~clk;
 wire received;
 wire [7:0] byte_out;
 uart_rx #(.CLKS_PER_BIT(CPB)) monitor(clk,1'b0,tx,received,byte_out);
 reg [7:0] result[0:7];
 integer received_count=0;
 always @(posedge clk) if(received) begin
  if(received_count<8) result[received_count]=byte_out;
  received_count=received_count+1;
 end
 task send_byte(input [7:0] b);
  integer i;
  begin
   @(negedge clk); rx=0; repeat(CPB) @(negedge clk);
   for(i=0;i<8;i=i+1) begin rx=b[i]; repeat(CPB) @(negedge clk); end
   rx=1; repeat(CPB) @(negedge clk);
  end
 endtask
 task packet(input [7:0] seq,op,a,input [31:0] value,input bad,
             input [7:0] err,input [31:0] expected);
  reg [7:0] check;
  integer timeout;
  begin
   received_count=0;
   check=8'ha5^seq^op^a^value[7:0]^value[15:8]^value[23:16]^value[31:24];
   send_byte(8'ha5); send_byte(seq); send_byte(op); send_byte(a);
   send_byte(value[7:0]); send_byte(value[15:8]); send_byte(value[23:16]); send_byte(value[31:24]);
   send_byte(check ^ {7'b0,bad});
   timeout=0;
   while(received_count<8 && timeout<2000) begin @(negedge clk); timeout=timeout+1; end
   if(received_count!=8) $fatal(1,"UART reply timeout seq %0d count %0d",seq,received_count);
   if(result[0]!=8'h5a || result[1]!=seq || result[2]!=err ||
      {result[6],result[5],result[4],result[3]}!==expected)
    $fatal(1,"UART response mismatch seq %0d error %0d data %h",seq,result[2],{result[6],result[5],result[4],result[3]});
   if((result[0]^result[1]^result[2]^result[3]^result[4]^result[5]^result[6])!==result[7])
    $fatal(1,"bad reply checksum");
   repeat(20) @(negedge clk);
  end
 endtask
 initial begin
  repeat(300) @(negedge clk);
  packet(1,0,0,0,0,0,32'h504d0001);
  packet(2,1,4,0,0,0,0);
  packet(3,1,24,1,0,0,0);
  packet(4,0,8,0,0,0,0);
  packet(5,0,40,0,0,0,1500);
  packet(6,1,12,35,1,7,0); // checksum corruption cannot mutate the cap
  packet(7,0,12,0,0,0,250);
  packet(8,1,4,4,0,1,0);
  packet(9,1,16,95000,0,0,0);
  packet(10,0,8,0,0,0,3);
  packet(11,1,16,40000,0,0,0);
  packet(12,1,52,1,0,0,0);
  packet(13,1,24,1,0,0,0);
  packet(14,0,20,0,0,0,1);
  packet(15,1,24,2,0,0,0);
  packet(16,0,36,0,0,0,6);
  send_byte(8'ha5); send_byte(17); repeat(2200) @(negedge clk);
  packet(18,0,0,0,0,0,32'h504d0001);
  packet(19,2,0,0,0,7,0); // unknown opcode
  // Reset button reinitializes controller and framing state.
  btn=0; repeat(10) @(negedge clk); btn=1; repeat(10) @(negedge clk);
  packet(20,0,12,0,0,0,250);
  $display("PASS full UART: framing, ID, transitions, checksum rejection, thermal, stall/abort, resync, reset");
  $finish;
 end
 initial begin #2000000; $fatal(1,"UART simulation timeout"); end
endmodule
