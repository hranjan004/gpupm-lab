// SPDX-License-Identifier: GPL-2.0-only
// Synthesizable counterpart of core/pm_model.c. All values are modeled telemetry.
module pm_core(
 input wire clk, reset, tick,
 input wire req, wr,
 input wire [7:0] addr,
 input wire [31:0] wdata,
 output reg ack,
 output reg [7:0] error,
 output reg [31:0] rdata,
 output wire irq,
 output wire [1:0] pstate,
 output wire busy, failed,
 output wire [447:0] monitor
);
 reg [1:0] target, current_state;
 reg [7:0] limit_w;
 reg [16:0] temp_mc;
 reg [3:0] status;
 reg [1:0] irq_status, irq_mask;
 reg [2:0] last_error, fault;
 reg [31:0] sequence_id;
 // Only table values can reach these read-only registers (1500 MHz / 950 mV
 // maximum). Keep comparisons at their actual widths; read_reg zero-extends
 // them to the unchanged 32-bit ABI.
 reg [10:0] freq;
 reg [9:0] volt;
 genvar m;
 generate for(m=0;m<14;m=m+1) begin
  assign monitor[m*32 +: 32]=read_reg(m*4);
 end endgenerate
 assign pstate = current_state;
 assign busy = status[0];
 assign failed = status[2];
 assign irq = !fault[2] && |(irq_status & irq_mask);
 function [10:0] mhz(input [1:0] s);
  case(s) 0:mhz=1500; 1:mhz=1000; 2:mhz=600; 3:mhz=300; endcase
 endfunction
 function [9:0] mv(input [1:0] s);
  case(s) 0:mv=950; 1:mv=850; 2:mv=750; 3:mv=650; endcase
 endfunction
 function [7:0] watts(input [1:0] s);
  case(s) 0:watts=200; 1:watts=125; 2:watts=70; 3:watts=35; endcase
 endfunction
 function [31:0] read_reg(input [7:0] a);
  case(a)
   'h00:read_reg=32'h504d0001; 'h04:read_reg={30'b0,target};
   'h08:read_reg={30'b0,current_state}; 'h0c:read_reg=limit_w;
   'h10:read_reg=temp_mc; 'h14:read_reg=status; 'h18:read_reg=0;
   'h1c:read_reg=irq_status; 'h20:read_reg=irq_mask;
   'h24:read_reg=last_error; 'h28:read_reg=freq; 'h2c:read_reg=volt;
   'h30:read_reg=sequence_id; 'h34:read_reg=fault;
   default:read_reg=32'hffffffff;
  endcase
 endfunction
 task safe_state;
  begin freq<=300; volt<=650; current_state<=3; end
 endtask
 task fail_state(input [2:0] code);
  begin
   safe_state(); last_error<=code;
   status<=(code==4) ? 12 : 4;
   irq_status<=irq_status|2;
  end
 endtask
 always @(posedge clk) begin
  ack<=0;
  if(reset) begin
   target<=3; current_state<=3; limit_w<=250; temp_mc<=40000;
   status<=0; irq_status<=0; irq_mask<=3; last_error<=0;
   freq<=300; volt<=650; sequence_id<=0; fault<=0;
   error<=0; rdata<=0;
  end else if(req) begin
   ack<=1; error<=0; rdata<=wr ? 0 : read_reg(addr);
   if(wr) begin
    case(addr)
     'h1c:irq_status<=irq_status & ~(wdata & 3);
     'h20:if(|wdata[31:2]) error<=1; else irq_mask<=wdata[1:0];
     'h10:begin
      if((|wdata[31:17]) || wdata[16:0]>17'd125000) error<=1;
      else begin temp_mc<=wdata[16:0]; if(wdata[16:0]>=17'd95000) fail_state(4); end
     end
     'h34:begin
      if(|wdata[31:3]) error<=1;
      else if(busy) error<=2;
      else fault<=wdata[2:0];
     end
     'h04:begin
      if(|wdata[31:2]) error<=1;
      else if(busy) error<=2;
      else target<=wdata[1:0];
     end
     'h0c:begin
      if((|wdata[31:8]) || wdata[7:0]<8'd35 || wdata[7:0]>8'd250) error<=1;
      else if(busy) error<=2;
      else begin limit_w<=wdata[7:0]; if(watts(current_state)>wdata[7:0]) safe_state(); end
     end
     'h18:begin
      if(wdata==2) fail_state(6);
      else if(wdata!=1) error<=1;
      else if(busy) error<=2;
      else if(watts(target)>limit_w) error<=3;
      else if(temp_mc>=17'd85000 && target<current_state) error<=4;
      else if(temp_mc>=17'd95000 && target!=3) error<=4;
      else begin status<=1; last_error<=0; irq_status<=0; sequence_id<=sequence_id+1; end
     end
     default:error<=1;
    endcase
   end
  end else if(tick && busy) begin
   if(fault[0]) begin end
   else if(fault[1]) fail_state(5);
   else if(freq>mhz(target)) freq<=mhz(target);
   else if(volt<mv(target)) volt<=mv(target);
   else if(freq!=mhz(target)) freq<=mhz(target);
   else if(volt!=mv(target)) volt<=mv(target);
   else begin current_state<=target; status<=2; irq_status<=irq_status|1; end
  end
 end
endmodule
