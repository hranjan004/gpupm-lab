`timescale 1ns/1ps
module tb_video;
 reg clk=0,reset=1;
 reg [447:0] monitor=0;
 wire hs,vs,de;
 wire [3:0] r,g,b;
 pm_video dut(clk,reset,monitor,hs,vs,de,r,g,b);
 always #5 clk=~clk;
 integer x,y,active_count=0,ink_count=0,fd;
 initial begin
  monitor[0 +:32]=32'h504d0001;
  monitor[4*32 +:32]=40000;
  monitor[2*32 +:32]=3;
  monitor[3*32 +:32]=250;
  monitor[10*32 +:32]=300;
  monitor[11*32 +:32]=650;
  repeat(2) @(negedge clk); reset=0;
  fd=$fopen("../build/fpga/dvi-frame.ppm","w");
  $fwrite(fd,"P3\n640 480\n255\n");
  repeat(3) @(negedge clk);
  for(y=0;y<525;y=y+1) for(x=0;x<800;x=x+1) begin
   @(posedge clk); #1;
   if(hs!==!(x>=656&&x<752))$fatal(1,"hsync %d %d",x,y);
   if(vs!==!(y>=490&&y<492))$fatal(1,"vsync %d %d",x,y);
   if(de!==(x<640&&y<480))$fatal(1,"DE %d %d",x,y);
   if(!de && {r,g,b}!==0)$fatal(1,"nonblack blanking");
   if(de) begin
    active_count=active_count+1;
    if({r,g,b}!=12'h123)ink_count=ink_count+1;
    $fwrite(fd,"%0d %0d %0d\n",r*17,g*17,b*17);
   end
   // First glyph G at row 1 column 1: top row 01111.
   if(y==16 && x==18 && {r,g,b}!==12'h3f9)$fatal(1,"header glyph");
   if(y==16 && x==16 && {r,g,b}!==12'h123)$fatal(1,"glyph spacing");
   if(y==100 && x==0)monitor[2*32 +:32]=0;
   if((y<524 || x<796) && dut.snapshot[2*32 +:32]!==3)$fatal(1,"torn frame snapshot");
   @(negedge clk);
  end
  $fclose(fd);
  if(active_count!=307200 || ink_count<10000)$fatal(1,"frame counts");
  @(posedge clk); #1;
  if(dut.snapshot[2*32 +:32]!==0)$fatal(1,"next frame snapshot missing");
  @(negedge clk);reset=1;
  @(posedge clk);#1;
  if(de!==0 || {r,g,b}!==0)$fatal(1,"reset blanking");
  $display("PASS video: 420000 pixel periods, sync, blanking, glyph, atomic frame snapshot and reset; %0d text pixels",ink_count);
  $finish;
 end
endmodule
