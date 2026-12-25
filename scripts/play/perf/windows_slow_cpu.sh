#!/bin/bash
# A slow PC from this one: windows_slow_cpu.sh PERCENT COMMAND...: the active power plan's processor speed (plugged in) is held at PERCENT of the base clock while COMMAND runs, and the
# old values are put back on any exit (40 is 1.3 GHz here; with windows_soak.py --affinity 5 about an old two-core laptop). Needs the person's word: it changes a Windows setting.
set -u
percent="${1:?percent}"
shift
power() { (cd /mnt/c && powercfg.exe "$@" | tr -d '\r'); }
plan=$(power /getactivescheme | grep -oE '[0-9a-f]{8}(-[0-9a-f]{4}){3}-[0-9a-f]{12}')
old() { power /query "$plan" sub_processor "$1" | sed -n 's/.*Current AC Power Setting Index: //p'; }
most=$(old PROCTHROTTLEMAX) least=$(old PROCTHROTTLEMIN)
[ -n "$most" ] && [ -n "$least" ] || { echo "cannot read the power plan"; exit 1; }
back() {
    power /setacvalueindex "$plan" sub_processor PROCTHROTTLEMAX $((most))
    power /setacvalueindex "$plan" sub_processor PROCTHROTTLEMIN $((least))
    power /setactive "$plan"
    echo "power plan $plan: maximum $(old PROCTHROTTLEMAX), minimum $(old PROCTHROTTLEMIN) (before: $most, $least)"
}
trap back EXIT
trap 'exit 1' INT TERM HUP
power /setacvalueindex "$plan" sub_processor PROCTHROTTLEMIN 5
power /setacvalueindex "$plan" sub_processor PROCTHROTTLEMAX "$percent"
power /setactive "$plan"
sleep 3
"$@"
