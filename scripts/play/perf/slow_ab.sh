#!/usr/bin/env bash
# slow_ab.sh LEVEL ROUNDS TAG[+VAR=value]...: builds of intel.py setup timed in turn through zink with the processor slow for the game only (slow_threads.c): a laptop on battery.
# SLOW=87 (percent held; unset: full speed), CAP=60 (frame rate), FR=450 (frames), MIN=3000 (draws a frame), EXTRA="VAR=value ..." (Tokyo: level 7 with OT_LEVEL_SET, OT_IMPORT_DIR). Night, snow.
cd "$(dirname "$0")/../../.." || exit 1
mkdir -p build/play/perf/slow
gcc -O2 -shared -fPIC -o build/play/perf/slow/slow.so scripts/play/perf/slow_threads.c -ldl -lpthread || exit 1
 L=$1; R=$2; shift 2
W='OT_ATMOSPHERE=hour=21.25,weather=snow,intensity=0.4,wind=0.0,wet=0.6,cover=0.6,mist=0.40'
for r in $(seq $R); do for v in "$@"; do IFS=+ read -r t e e2 <<<"$v"
timeout 60 .tools/venv/bin/python scripts/play/perf/intel.py run $t --level $L --zink --frames ${FR:-450} --label ab$r OT_FRAME_RATE=${CAP:-60} "$W" ${SLOW:+LD_PRELOAD=$PWD/build/play/perf/slow/slow.so} LP_NUM_THREADS=8 SLOW_AFTER=4 SLOW_SHARE=${SLOW:-0} $EXTRA $e $e2 >/dev/null
.tools/venv/bin/python -I - "$v" $r build/play/perf/intel/$t/ab$r.txt ${MIN:-3000} <<'P'
import re,sys,statistics as st
v,r,f,mn=sys.argv[1:]
rows=[];d=0;c=None
for l in open(f,errors='replace'):
    m=re.match(r'video: fps \d+ .*per frame: (\d+) draws',l)
    if m: d=int(m[1])
    m=re.search(r'frame split ([\d.]+) ms \| game update ([\d.]+) \(frame limiter wait ([\d.]+)\), game drawing ([\d.]+) \| video calls ([\d.]+).*?swap ([\d.]+).*?GPU ([\d.]+)',l)
    if m: c=[float(x) for x in m.groups()]
    m=re.search(r'state ([\d.]+), cover ([\d.]+), search ([\d.]+), queue ([\d.]+) \| flush: order ([\d.]+), upload ([\d.]+), depth first ([\d.]+), replay ([\d.]+)',l)
    if m and c and d>=int(mn): rows.append(c+[float(x) for x in m.groups()])
rows=rows[4:]
k='frame upd wait drw vid swap gpu | state cover search queue order upl depth replay'.replace('| ','').split()
print(f'{v:28} r{r} n{len(rows):2}',*[f'{a} {st.median(x[i] for x in rows):.2f}' for i,a in enumerate(k)] if rows else ['none'])
P
done; done
