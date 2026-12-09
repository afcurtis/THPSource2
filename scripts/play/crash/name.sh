#!/bin/bash
# name.sh RUN_FOLDER [DLL]: names a crash's place and its caller words (a run's run.txt from the launcher's Logs\runs) with the functions of the 64-bit standalone DLL.
# DLL defaults to the test install's Build\opentony_standalone.dll ($OT_TEST_INSTALL); its symbols are those of the matching build/hooks/kits64 DLL (same bytes) when
# the installed one has none. Prints each address with its function.
set -e
run="$1/run.txt"
dll="${2:-${OT_TEST_INSTALL:-/mnt/c/VSCode/THPS2/THPSource2-test}/Build/opentony_standalone.dll}"
built=~/THPSource2/build/hooks/kits64/opentony_standalone.dll
if [ "$(md5sum < "$dll")" != "$(md5sum < "$built")" ]; then
    echo "note: $dll differs from $built: names may be wrong (rebuild that commit: see the run's build.txt)" >&2
fi
sym=$(command -v llvm-symbolizer-21 || command -v llvm-symbolizer)
base=$(llvm-objdump-21 -p "$built" | awk '/ImageBase/{print $2}')
crash=$(grep -o "opentony_standalone.dll +[0-9a-f]*" "$run" | head -1 | awk '{print $2}' | tr -d +)
{
    [ -n "$crash" ] && echo "crash 0x$crash"
    grep -o "caller 0x[0-9a-f]*" "$run" | awk '{print "caller", $2}'
} | while read -r what offset; do
    address=$(printf '0x%x' $((0x$base + offset)))
    printf '%-7s %-12s %s\n' "$what" "$offset" "$("$sym" --obj="$built" --functions=linkage --demangle "$address" | head -1)"
done
