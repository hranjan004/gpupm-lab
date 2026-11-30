#!/bin/sh
set -eu
CLI=${1:-./build/pmctl}
reject() {
 if "$CLI" --emulate "$@" >/dev/null 2>&1; then
  echo "FAIL CLI accepted: $*" >&2
  exit 1
 fi
}
reject set -1
reject set 4
reject set 4294967296
reject set 1suffix
reject set ''
reject limit 34
reject temp 125001
reject fault 8
reject bench 0
reject stress 0 10
reject unknown 1
OUTPUT=$("$CLI" --emulate demo)
printf '%s\n' "$OUTPUT" | grep -q 'pstate=0 target=0'
printf '%s\n' "$OUTPUT" | grep -q 'pstate=3 target=0 limit_w=70'
printf '%s\n' "$OUTPUT" | grep -q 'pstate=2 target=2 limit_w=70'
echo 'PASS CLI argument validation and complete demo session'
