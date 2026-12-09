#!/bin/bash
mkdir -p "$HOME/THPSource2/build/play/capture"  # outputs stay in build/ (scripts/play/README.md)
# hud_gap.sh: session 23's forced-call capture of Gap_ApplyDefinitionState (group panel, fixture hud-calls-gapA)
cd ~/THPSource2
bash scripts/play/capture/forced_calls.sh panel 48f690 "${1:-300}" "${2:-23}" build/play/capture/hgaA.ndjson > build/play/capture/hgaA.log 2>&1
tail -1 build/play/capture/hgaA.log
source .tools/venv/bin/activate
python scripts/make_career_calls_fixture.py build/play/capture/hgaA.ndjson re/evidence/fixtures/hud-calls-gapA.txt --title "Retail forced calls (10g s23): Gap_ApplyDefinitionState" --curated | head -3
echo CAP23DONE
