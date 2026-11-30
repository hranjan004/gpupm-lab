// SPDX-License-Identifier: GPL-2.0-only
// UART-only board wrapper keeps the internal monitor bus off physical pins.
module uart_top(input CLK,RX,BTN_N,output TX,LEDR_N,LEDG_N);
 top control(CLK,RX,BTN_N,TX,LEDR_N,LEDG_N,,);
endmodule
