#!/bin/sh
set -eu
P=/sys/devices/platform/gpupm-emu
ok() { echo "PASS $*"; }
expect_fail() {
 if "$@"; then echo "FAIL expected rejection: $*"; return 1; fi
}
field() { cat "$P/status" | grep -q "$1"; }
/test_model
insmod /gpupm.ko
field 'pstate=3 '
/pmctl set 0
field 'pstate=0 '
/pmctl set 3
expect_fail /pmctl set 4
expect_fail /pmctl limit 34
expect_fail /pmctl temp 125001
expect_fail sh -c "echo garbage > $P/pstate"
ok 'sysfs parsing and range validation'
/pmctl limit 70
expect_fail /pmctl set 0
/pmctl set 2
/pmctl limit 35
field 'pstate=3 '
/pmctl limit 250
/pmctl temp 85000
expect_fail /pmctl set 0
/pmctl temp 40000
/pmctl set 0
/pmctl temp 95000
field 'pstate=3 '
field 'error=4 '
/pmctl temp 40000
ok 'power limits and thermal protection'
/pmctl fault 2
expect_fail /pmctl set 0
field 'error=5 '
/pmctl fault 1
expect_fail /pmctl set 0
field 'timeouts=1 '
field 'pstate=3 '
/pmctl fault 0
/pmctl set 0
/pmctl fault 4
/pmctl set 3
field 'lost_irqs=1 '
/pmctl fault 0
/pmctl set 0
ok 'completion, timeout abort/recovery, fault, lost software IRQ'
/pmctl stress 8 50
/pmctl bench 200
ok '400 concurrent sysfs requests and 200 latency samples'
# All callbacks must drain safely when sysfs attributes disappear.
/pmctl stress 4 100 >/tmp/unload-client.log 2>&1 &
CLIENT=$!
sleep 0.03
rmmod gpupm
wait "$CLIENT" || true
[ ! -e "$P/status" ]
for i in $(seq 1 10); do
 insmod /gpupm.ko
 /pmctl set 0
 rmmod gpupm
done
ok 'remove during active clients and 10 reload cycles'
