`timescale 1ns/1ps
// Numeric-cell scoreboard independent of the DUT's row/nibble pipeline.
module tb_video_values;
 reg clk=0,reset=1;
 reg [447:0] monitor=0,expected;
 wire hs,vs,de;
 wire [3:0] r,g,b;
 pm_video dut(clk,reset,monitor,hs,vs,de,r,g,b);
 always #5 clk=~clk;
 function [34:0] hex_glyph(input [3:0] n);
  case(n)
   0:hex_glyph=35'b01110100011001110101110011000101110;
   1:hex_glyph=35'b00100011000010000100001000010001110;
   2:hex_glyph=35'b01110100010000100010001000100011111;
   3:hex_glyph=35'b11110000010000101110000010000111110;
   4:hex_glyph=35'b00010001100101010010111110001000010;
   5:hex_glyph=35'b11111100001000011110000010000111110;
   6:hex_glyph=35'b01110100001000011110100011000101110;
   7:hex_glyph=35'b11111000010001000100010000100001000;
   8:hex_glyph=35'b01110100011000101110100011000101110;
   9:hex_glyph=35'b01110100011000101111000010000101110;
   10:hex_glyph=35'b01110100011000111111100011000110001;
   11:hex_glyph=35'b11110100011000111110100011000111110;
   12:hex_glyph=35'b01111100001000010000100001000001111;
   13:hex_glyph=35'b11110100011000110001100011000111110;
   14:hex_glyph=35'b11111100001000011110100001000011111;
   15:hex_glyph=35'b11111100001000011110100001000010000;
  endcase
 endfunction
 integer frame,x,y,i,row,col,gx,gy,checks=0;
 reg [31:0] word_value;
 reg [34:0] bits;
 reg [11:0] color;
 initial begin
  for(i=0;i<14;i=i+1)monitor[i*32 +:32]=32'h01234567 ^ (32'h11111111*i);
  expected=monitor;
  repeat(2) @(negedge clk);reset=0;
  repeat(3) @(negedge clk);
  for(frame=0;frame<2;frame=frame+1) begin
   for(y=0;y<525;y=y+1) for(x=0;x<800;x=x+1) begin
    @(posedge clk);#1;
    if(hs!==!(x>=656&&x<752)||vs!==!(y>=490&&y<492)||de!==(x<640&&y<480))
     $fatal(1,"timing frame=%0d x=%0d y=%0d",frame,x,y);
    row=y/16;col=x/16;gx=(x%16)/2;gy=(y%16)/2;
    if(row>=4&&row<=17&&col>=25&&col<=32) begin
     word_value=expected[(row-4)*32 +:32];
     bits=hex_glyph((word_value >> (4*(32-col))) & 15);
     color=12'h123;
     if(gx<5&&gy<7&&bits[34-gy*5-gx])color=(row==9&&expected[162])?12'hf44:12'hdfe;
     if({r,g,b}!==color)$fatal(1,"hex pixel frame=%0d row=%0d col=%0d x=%0d y=%0d actual=%h expected=%h",frame,row,col,x,y,{r,g,b},color);
     checks=checks+1;
    end
    // Changes mid-frame must appear only in the next coherent snapshot.
    if(y==100&&x==0)monitor=~monitor;
    @(negedge clk);
   end
   expected=monitor;
  end
  reset=1;@(posedge clk);#1;
  if(de!==0||{r,g,b}!==0)$fatal(1,"reset blanking");
  $display("PASS video values: %0d numeric pixels, two frames, all 14 registers, failure color and atomic snapshot",checks);
  $finish;
 end
endmodule
