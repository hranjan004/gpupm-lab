`timescale 1ns/1ps
module tb_core;
 reg clk=0, reset=1, tick=0, req=0, wr=0;
 reg [7:0] addr=0;
 reg [31:0] wdata=0;
 wire ack, irq, busy, failed;
 wire [7:0] error;
 wire [31:0] rdata;
 wire [1:0] pstate;
 pm_core dut(clk,reset,tick,req,wr,addr,wdata,ack,error,rdata,irq,pstate,busy,failed,);
 always #5 clk=~clk;
 integer fd, count=0, rc, i;
 reg [31:0] op,a,v,expected_error,expected[0:13],expected_irq;
 initial begin
  repeat(2) @(negedge clk); reset=0;
  fd=$fopen("../build/fpga/vectors.hex","r");
  if(!fd) $fatal(1,"missing vectors");
  while(!$feof(fd)) begin
   rc=$fscanf(fd,"%h %h %h %h",op,a,v,expected_error);
   if(rc==4) begin
    for(i=0;i<14;i=i+1) rc=$fscanf(fd,"%h",expected[i]);
    rc=$fscanf(fd,"%h",expected_irq);
    @(negedge clk); addr=a[7:0]; wdata=v; req=(op!=1); wr=(op==0); tick=(op==1);
    @(posedge clk); #1;
    if(op==0 && error!==expected_error[7:0]) $fatal(1,"error mismatch op %0d",count);
    for(i=0;i<14;i=i+1)
     if(dut.read_reg(i*4)!==expected[i])
      $fatal(1,"register mismatch op=%0d offset=%h actual=%h expected=%h",count,i*4,dut.read_reg(i*4),expected[i]);
    if(irq!==expected_irq[0]) $fatal(1,"IRQ mismatch op %0d",count);
    @(negedge clk); req=0; tick=0;
    count=count+1;
   end
  end
  $display("PASS RTL/C differential: %0d operations, every register and IRQ compared",count);
  $finish;
 end
 initial begin #2000000; $fatal(1,"core simulation timeout"); end
endmodule
