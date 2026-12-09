"""run_front.py PROBE.py [GDB_COMMAND ...]: retail THawk2 headless under GDB, movies skipped, no level launch, PROBE.py sourced (batch: the run ends when the probe stops).

For the frontend probes (re/gdb/probes/frontend_trace.py, frontend_netflag.py); recipe in re/evidence/functions/frontend-capture-harness.md.
Rewritten 2026-12-09 from that page's description (the original was never tracked); that page's recipe reproduces frontend-calls-trace-mainmenu.txt
below its title line. run_gdb_level.py is the same with a level launch.
"""

import sys
from types import SimpleNamespace

from tony.commands import debug_game

script = sys.argv[1]
extra = sys.argv[2:]
args = SimpleNamespace(
    level=None,
    headless=True,
    unmute=True,
    screenshot=None,
    record=None,
    session=None,
    port=None,
    pid=None,
    game_args=[],
    gdb_commands=["tony-skip-movies", f"source {script}", *extra, "continue"],
    gdb_batch=True,
    virtual_desktop=False,
    headless_launch=True,
)
sys.exit(debug_game(args))
