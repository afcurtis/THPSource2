#!/bin/bash
# W10: every level's Default and four stops (scripts/play/shots/hours.sh) one after another: scripts/play/shots/all_hours.sh PREFIX [FRAME] [LEVELS...]
#   -> build/play/shots/<PREFIX>_L<n>_sheet.png and build/play/shots/<PREFIX>_L<n>_<stop>/frame.bgrx; build/play/shots/<PREFIX>.done when finished
cd "$HOME/THPSource2" || exit 1
prefix=$1; frame=${2:-60}; shift 2 2>/dev/null
levels=("$@"); [ ${#levels[@]} -eq 0 ] && levels=(0 1 2 3 4 5 6 7 8 9 10 11 12)
rm -f "build/play/shots/${prefix}.done"
for level in "${levels[@]}"; do
  bash scripts/play/shots/hours.sh "$level" "${prefix}_L${level}" "$frame" 2>&1 | tail -2
done
touch "build/play/shots/${prefix}.done"
