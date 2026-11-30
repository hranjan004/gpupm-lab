BUILD := ../build/fpga
RTL := rtl/top.v rtl/pm_core.v rtl/uart.v rtl/uart_top.v
.PHONY: all test clean
all: $(BUILD)/gpupm.bin
$(BUILD):
	mkdir -p $@
$(BUILD)/gpupm.json: $(RTL) | $(BUILD)
	yosys -ql $(BUILD)/synthesis.log -p 'read_verilog $(RTL); synth_ice40 -top uart_top -json $@'
$(BUILD)/gpupm.asc: $(BUILD)/gpupm.json constraints/icebreaker.pcf
	nextpnr-ice40 --up5k --package sg48 --freq 12 --json $< --pcf constraints/icebreaker.pcf --asc $@ --report $(BUILD)/timing.json --log $(BUILD)/place-route.log
$(BUILD)/gpupm.bin: $(BUILD)/gpupm.asc
	icepack $< $@
test: | $(BUILD)
	python3 tests/differential.py
	iverilog -g2012 -s tb_uart -o $(BUILD)/tb_uart $(RTL) tests/tb_uart.v
	vvp $(BUILD)/tb_uart
clean:
	rm -rf $(BUILD)

# Optional physical DVI target; the UART-only image remains available.
DVI_RTL := $(filter-out rtl/uart_top.v,$(RTL)) rtl/dvi_top.v rtl/pm_video.v
.PHONY: dvi
dvi: $(BUILD)/gpupm-dvi.bin
$(BUILD)/gpupm-dvi.json: $(DVI_RTL) | $(BUILD)
	yosys -ql $(BUILD)/dvi-synthesis.log -p 'read_verilog $(DVI_RTL); synth_ice40 -top dvi_top -json $@'
$(BUILD)/gpupm-dvi.asc: $(BUILD)/gpupm-dvi.json constraints/icebreaker-dvi.pcf
	nextpnr-ice40 --up5k --package sg48 --freq 25.125 --json $< --pcf constraints/icebreaker-dvi.pcf --asc $@ --report $(BUILD)/dvi-timing.json --log $(BUILD)/dvi-place-route.log
$(BUILD)/gpupm-dvi.bin: $(BUILD)/gpupm-dvi.asc
	icepack $< $@
.PHONY: video-test
video-test: | $(BUILD)
	iverilog -g2012 -s tb_video -o $(BUILD)/tb_video rtl/pm_video.v tests/tb_video.v
	vvp $(BUILD)/tb_video
	iverilog -g2012 -s tb_video_values -o $(BUILD)/tb_video_values rtl/pm_video.v tests/tb_video_values.v
	vvp $(BUILD)/tb_video_values
