#!/bin/bash
# SPDX-License-Identifier: MIT
# Hardware tests. Usage: tests/run.sh <prepared mesa source> <build dir>
# TEST_DEVICE_LOSS=1 also runs a test that loses its own GPU device on purpose.
# Needs clang or gcc, glslangValidator and the Vulkan loader (libvulkan.so.1).
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
SRC=$(realpath "$1") BUILD=$(realpath "$2")
OUT=$(mktemp -d) CC=${CC:-cc} fail=0
trap 'rm -rf "$OUT"' EXIT
export VK_DRIVER_FILES=$(ls "$BUILD"/src/freedreno/vulkan/freedreno_devenv_icd.*.json)
export MESA_LOG_LEVEL=${MESA_LOG_LEVEL:-error} SPV=$OUT/t.comp.spv
LOADER=${VULKAN_LOADER:-$(ldconfig -p | awk '/libvulkan.so.1 /{print $NF; exit}')}

for s in "$HERE"/shaders/*; do
   glslangValidator --target-env vulkan1.2 -V "$s" -o "$OUT/$(basename "$s").spv" >/dev/null || exit 1
done
for p in scenarios compute; do
   "$CC" -O2 -w -I"$SRC/include" "$HERE/$p.c" -o "$OUT/$p" "$LOADER" || exit 1
done
for p in submit_min submit_limit; do
   "$CC" -std=gnu11 -O1 -w -I"$SRC/include/drm-uapi" "$HERE/$p.c" -o "$OUT/$p" || exit 1
done

PM4=$(dirname "$(find "$BUILD/src/freedreno/registers" -name adreno_pm4.xml.h | head -1)")
sed 's/^static const uint64_t FAKE_ADDRESS_SPACE_SIZE/static uint64_t FAKE_ADDRESS_SPACE_SIZE/' \
   "$SRC/src/freedreno/decode/replay.c" >"$OUT/replay.c"
"$CC" -std=gnu11 -O1 -w -D_GNU_SOURCE -DHAVE_ENDIAN_H -DREPLAY_C="\"$OUT/replay.c\"" -I"$PM4" \
   -I"$SRC/include" -I"$SRC/src" -I"$BUILD/src" -I"$SRC/src/freedreno/decode" \
   -I"$SRC/src/freedreno/common" "$HERE/layout_compare.c" "$BUILD/src/util/libmesa_util.a" \
   -lm -lpthread -o "$OUT/layout_compare" || exit 1
"$CC" -shared -fPIC -O1 -w -I"$SRC/include/drm-uapi" "$HERE/layout_capture.c" -ldl \
   -o "$OUT/layout_capture.so" || exit 1

check() { # name, expected exit status (0 = success, 1 = failure), command...
   local name=$1 want=$2 log rc; shift 2
   log=$(timeout 60 "$@" 2>&1); rc=$?
   if [ $((rc != 0)) = "$want" ]; then echo "ok    $name: $(tail -1 <<<"$log")"
   else echo "FAIL  $name (exit $rc)"; tail -5 <<<"$log"; fail=1; fi
}

check "minimal submit" 0 "$OUT/submit_min" go
check "123 IBs, 3092 bytes: accepted" 0 "$OUT/submit_limit" go 123 0
# Loses its own device on purpose, so it is opt-in.
[ -n "${TEST_DEVICE_LOSS:-}" ] &&
   check "124 IBs, 3116 bytes: device lost as expected" 1 "$OUT/submit_limit" go 124 0
for a in "65536 200" "1000 300" "4194304 8" "16777216 3"; do
   check "compute $a" 0 "$OUT/compute" $a
done
for t in bytes copy manycb timeline indirect churn big; do
   check "$t" 0 "$OUT/scenarios" $t "$OUT"
done
for t in copy manycb gfx; do
   LD_PRELOAD=$OUT/layout_capture.so DXG_CAPTURE=$OUT/capture timeout 60 \
      "$OUT/scenarios" $t "$OUT" >/dev/null 2>&1
done
check "private data identical to Mesa's replay.c" 0 "$OUT/layout_compare" "$OUT/capture"
for m in "" sysmem gmem; do
   TU_DEBUG=$m check "gfx TU_DEBUG=$m" 0 "$OUT/scenarios" gfx "$OUT"
done
n=0 # an intermittent hang once got past the single runs above
for i in $(seq 20); do
   TU_DEBUG=$([ $((i % 2)) = 0 ] && echo gmem) timeout 60 "$OUT/scenarios" gfx "$OUT" >/dev/null 2>&1 && n=$((n + 1))
done
if [ $n = 20 ]; then echo "ok    gfx 20 more times"; else echo "FAIL  gfx: $n of 20 passed"; fail=1; fi
for i in 1 2 3 4; do "$OUT/compute" 262144 40 >"$OUT/p$i" 2>&1 & done; wait
if [ "$(grep -l 'RESULT PASS' "$OUT"/p? | wc -l)" = 4 ]; then echo "ok    4 processes at once"; else echo "FAIL  4 processes at once"; fail=1; fi
"$OUT/compute" 16777216 50 >/dev/null 2>&1 & k=$!
sleep 1.2; kill -9 $k; wait $k 2>/dev/null
check "works after kill -9 of a busy process" 0 "$OUT/compute" 65536 50

[ $fail = 0 ] && echo "ALL PASSED" || echo "SOME TESTS FAILED"
exit $fail
