// SPDX-License-Identifier: GPL-2.0-only
// Same verified PLL and parallel-DVI mapping as the user's working triangle design.
module dvi_top(input CLK,RX,BTN_N, output TX,LEDR_N,LEDG_N,
 output dvi_clk,dvi_hs,dvi_vs,dvi_de,
 output [3:0] dvi_r,dvi_g,dvi_b);
 wire pixel,locked;
 SB_PLL40_PAD #(.FEEDBACK_PATH("SIMPLE"),.DIVR(4'd0),.DIVF(7'd66),
 .DIVQ(3'd5),.FILTER_RANGE(3'd1)) pll(.PACKAGEPIN(CLK),.PLLOUTGLOBAL(pixel),
 .LOCK(locked),.RESETB(1'b1),.BYPASS(1'b0));
 reg [2:0] ready=0;
 wire reset_n=BTN_N && locked;
 always @(posedge pixel or negedge reset_n)
  if(!reset_n) ready<=0; else ready<={ready[1:0],1'b1};
 wire [447:0] monitor;
 wire reset;
 top #(.CLKS_PER_BIT(218),.TICK_CYCLES(25125),.FRAME_TIMEOUT(502500))
 control(pixel,RX,ready[2],TX,LEDR_N,LEDG_N,monitor,reset);
 pm_video display(pixel,reset,monitor,dvi_hs,dvi_vs,dvi_de,dvi_r,dvi_g,dvi_b);
 SB_IO #(.PIN_TYPE(6'b010000)) clock_out(.PACKAGE_PIN(dvi_clk),
 .OUTPUT_CLK(pixel),.D_OUT_0(1'b0),.D_OUT_1(1'b1));
endmodule
