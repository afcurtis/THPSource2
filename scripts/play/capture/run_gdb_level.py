"""run_gdb_level.py PROBE.py [GDB_COMMAND ...]: retail THawk2 headless on a loaded level under GDB with PROBE.py sourced (batch: the run ends when the probe stops).

The level index is $P44_LEVEL (default 12, Warehouse). Every capture/ shell script and the forced-call chain (run_calls.sh) launch their probe through this.
Recovered word for word from a 2026-11-10 transcript (untracked until 2026-12-09).
"""

import os
import sys
from types import SimpleNamespace

from tony.commands import _level_debug_args, debug_game

script = sys.argv[1]
extra = sys.argv[2:]
args = SimpleNamespace(
    level=int(os.environ.get("P44_LEVEL", "12")),
    headless=True,
    unmute=True,
    screenshot=None,
    record=None,
    session=None,
    port=None,
    pid=None,
    game_args=[],
    gdb_commands=[f"source {script}", *extra],
)
sys.exit(debug_game(_level_debug_args(args, batch=True, headless_launch=True)))
