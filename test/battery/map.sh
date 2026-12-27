#!/bin/bash
# which input pin gives which bit of the buttons word
export HEADN=1 SHOW='end,'; cd /tmp; bash /test/battery/see.sh warm /b/battery/cubevol 300 200 "0:158:0" >/dev/null
one() { bash /test/battery/see.sh m$1 /b/battery/cubevol 400 1 "0:158:0:$1" 2>/dev/null | grep -o 'word .*' | sed "s/^/pin $1 /"; }; export -f one
seq ${1:-0} ${2:-127} | xargs -P 8 -I{} bash -c 'one {}' | grep -v 'word 0$' | sort -k2n; rm -f /b/look/m[0-9]*_*.raw
