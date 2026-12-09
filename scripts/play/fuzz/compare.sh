#!/bin/bash
mkdir -p "$HOME/THPSource2/build/play/fuzz"  # outputs stay in build/ (scripts/play/README.md)
# compare.sh SEED...: each seed's inputs against retail (tony standalone warehouse); log build/play/fuzz/fuzz_compare.log; the yml files are removed afterwards
cd $HOME/THPSource2
.tools/venv/bin/python scripts/play/fuzz/to_yml.py "$@"
for s in "$@"; do
  ./tony.sh standalone warehouse hangar-fuzz$s 2>&1 | grep -E "hangar-fuzz$s:|FATAL" | cut -c1-300
done
rm -f re/scenarios/hangar-fuzz*.yml
echo done
