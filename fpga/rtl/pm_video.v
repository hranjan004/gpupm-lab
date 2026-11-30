// SPDX-License-Identifier: GPL-2.0-only
// RGB444 parallel video. Snapshot all registers together once per frame.
module pm_video(input clk,reset,input [447:0] monitor,
 output reg hs,vs,de,output reg [3:0] red,green,blue);
 reg [9:0] x=0,y=0;
 reg [447:0] snapshot=0;
 wire [5:0] col=x0[9:4];
 wire [4:0] row0=y0[8:4];
 wire [4:0] row=y[8:4];
 reg [319:0] line, line_d=0;
 reg [7:0] ch;
 reg [31:0] value, value_d=0;
 reg [3:0] nibble;
 reg [34:0] glyph, glyph_d=0;
 reg [7:0] ch_d=0;
 reg [9:0] x0=0,y0=0,x1=0,y1=0,x2=0,y2=0;
 reg valid0=0,valid1=0,valid2=0;
 reg failure0=0,failure1=0,failure2=0;
 wire active=valid2 && x2<640 && y2<480;
 wire ink=x2[3:1]<5 && y2[3:1]<7 && glyph_d[34-(y2[3:1]*5+x2[3:1])];
 always @* begin
  line=320'b0;
  case(row)
   1:line=" GPUPM - LIVE FPGA CONTROLLER           ";
   2:line=" DVI 640X480 - USB CONTROL              ";
   3:line=" REGISTER                VALUE HEX      ";
   4:line=" ID                                     ";
   5:line=" TARGET PSTATE                          ";
   6:line=" CURRENT PSTATE                         ";
   7:line=" POWER LIMIT W                          ";
   8:line=" INJECTED TEMP MC                       ";
   9:line=" STATUS                                 ";
   10:line=" COMMAND                                ";
   11:line=" IRQ STATUS                             ";
   12:line=" IRQ MASK                               ";
   13:line=" ERROR                                  ";
   14:line=" MODELED FREQ MHZ                       ";
   15:line=" MODELED VOLT MV                        ";
   16:line=" SEQUENCE                               ";
   17:line=" FAULT INJECTION                        ";
   19:line=" P0 1500MHZ 950MV   P1 1000MHZ 850MV    ";
   20:line=" P2  600MHZ 750MV   P3  300MHZ 650MV    ";
   22:line=" BOOST: VOLTAGE UP -> CLOCK UP          ";
   23:line=" REDUCE: CLOCK DOWN -> VOLTAGE DOWN     ";
   24:line=" FAULT OR THERMAL TRIP -> SAFE P3       ";
   26:line=" TELEMETRY MODELED - NO RAIL CONTROL    ";
   27:line=" STATUS HEX: 1 BUSY 2 DONE 4 FAILED     ";
   28:line=" TEMPERATURE IN MILLICELSIUS - HEX      ";
   default:line=320'b0;
  endcase
  // Register row selection before the character/nibble multiplexers. This
  // breaks the row -> wide register mux -> nibble -> ASCII critical path.
  value=0;
  case(row)
   4:value=snapshot[0 +: 32];
   5:value=snapshot[32 +: 32];
   6:value=snapshot[64 +: 32];
   7:value=snapshot[96 +: 32];
   8:value=snapshot[128 +: 32];
   9:value=snapshot[160 +: 32];
   10:value=snapshot[192 +: 32];
   11:value=snapshot[224 +: 32];
   12:value=snapshot[256 +: 32];
   13:value=snapshot[288 +: 32];
   14:value=snapshot[320 +: 32];
   15:value=snapshot[352 +: 32];
   16:value=snapshot[384 +: 32];
   17:value=snapshot[416 +: 32];
   default:value=0;
  endcase
 end
 always @* begin
  ch=0; nibble=0;
  if(col<40) ch=line_d[(39-col)*8 +: 8];
  if(row0>=4 && row0<=17 && col>=25 && col<=32) begin
   nibble=(value_d >> ((32-col)*4));
   ch=nibble<10 ? 8'd48+{4'b0,nibble} : 8'd55+{4'b0,nibble};
  end
 end
 always @* begin
  case(ch_d)
   8'd48:glyph=35'b01110100011001110101110011000101110;
   8'd49:glyph=35'b00100011000010000100001000010001110;
   8'd50:glyph=35'b01110100010000100010001000100011111;
   8'd51:glyph=35'b11110000010000101110000010000111110;
   8'd52:glyph=35'b00010001100101010010111110001000010;
   8'd53:glyph=35'b11111100001000011110000010000111110;
   8'd54:glyph=35'b01110100001000011110100011000101110;
   8'd55:glyph=35'b11111000010001000100010000100001000;
   8'd56:glyph=35'b01110100011000101110100011000101110;
   8'd57:glyph=35'b01110100011000101111000010000101110;
   8'd65:glyph=35'b01110100011000111111100011000110001;
   8'd66:glyph=35'b11110100011000111110100011000111110;
   8'd67:glyph=35'b01111100001000010000100001000001111;
   8'd68:glyph=35'b11110100011000110001100011000111110;
   8'd69:glyph=35'b11111100001000011110100001000011111;
   8'd70:glyph=35'b11111100001000011110100001000010000;
   8'd71:glyph=35'b01111100001000010111100011000101111;
   8'd72:glyph=35'b10001100011000111111100011000110001;
   8'd73:glyph=35'b01110001000010000100001000010001110;
   8'd74:glyph=35'b00111000100001000010100101001001100;
   8'd75:glyph=35'b10001100101010011000101001001010001;
   8'd76:glyph=35'b10000100001000010000100001000011111;
   8'd77:glyph=35'b10001110111010110101100011000110001;
   8'd78:glyph=35'b10001110011010110011100011000110001;
   8'd79:glyph=35'b01110100011000110001100011000101110;
   8'd80:glyph=35'b11110100011000111110100001000010000;
   8'd81:glyph=35'b01110100011000110001101011001001101;
   8'd82:glyph=35'b11110100011000111110101001001010001;
   8'd83:glyph=35'b01111100001000001110000010000111110;
   8'd84:glyph=35'b11111001000010000100001000010000100;
   8'd85:glyph=35'b10001100011000110001100011000101110;
   8'd86:glyph=35'b10001100011000110001100010101000100;
   8'd87:glyph=35'b10001100011000110101101011010101010;
   8'd88:glyph=35'b10001100010101000100010101000110001;
   8'd89:glyph=35'b10001100010101000100001000010000100;
   8'd90:glyph=35'b11111000010001000100010001000011111;
   8'd45:glyph=35'b00000000000000011111000000000000000;
   8'd62:glyph=35'b10000010000010000010001000100010000;
   8'd58:glyph=35'b00000001000010000000001000010000000;
   default:glyph=0;
  endcase
 end
 always @(posedge clk) begin
  if(reset) begin
   x<=0; y<=0; snapshot<=0; hs<=1; vs<=1; de<=0;
   red<=0; green<=0; blue<=0;
   line_d<=0;value_d<=0;ch_d<=0;glyph_d<=0;valid0<=0;valid1<=0;valid2<=0;
   x0<=0;y0<=0;x1<=0;y1<=0;x2<=0;y2<=0;failure0<=0;failure1<=0;failure2<=0;
  end else begin
   line_d<=line;value_d<=value;ch_d<=ch;glyph_d<=glyph;
   x0<=x;y0<=y;x1<=x0;y1<=y0;x2<=x1;y2<=y1;
   valid0<=1;valid1<=valid0;valid2<=valid1;
   failure0<=snapshot[162];failure1<=failure0;failure2<=failure1;
   if(x==799) begin x<=0; if(y==524)y<=0;else y<=y+1; end
   else x<=x+1;
   if(x==0 && y==0) snapshot<=monitor;
   hs<=!(x2>=656 && x2<752); vs<=!(y2>=490 && y2<492); de<=active;
   red<=0;green<=0;blue<=0;
   if(active) begin
    if(ink) begin
     red<=y2[8:4]==1 ? 4'h3 : 4'hd;
     green<=4'hf;blue<=y2[8:4]==1 ? 4'h9 : 4'he;
     if(y2[8:4]==9 && failure2) begin red<=15;green<=4;blue<=4;end
    end else begin red<=1;green<=2;blue<=3;end
   end
  end
 end
endmodule
