"""Run hidden and muted for 60 seconds, up to 600 if the expected state is late.

Sample the game's pointer to its loop state every 10 seconds. It is 0 until the
game has started and set up its memory, so it must become a RAM address.
The shared runner also checks that pictures advance and that the game exits.
"""

import importlib.util
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
_spec = importlib.util.spec_from_file_location(
    "port_common_smoke_boot",
    ROOT / "port-common" / "tools" / "smoke_boot.py",
)
shared = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(shared)

NAME = "Road_Rash_3D_Recompiled"
EXE = ROOT / "build-win" / f"{NAME}.exe" if sys.platform == "win32" else ROOT / "build-release" / NAME


def main(argv=None):
    args = [
        "--exe", str(EXE),
        "--disc", str(ROOT / "disc" / "Road Rash 3D (USA).cue"),
        "--bios", str(ROOT / "bios" / "SCPH1001.BIN"),
        "--out", str(ROOT / "analysis" / "smoke"),
        "--seconds", "60",
        "--max-seconds", "600",
        "--interval", "10",
        "--quit-wait", "120",
        "--clean-quit",
        "--consecutive", "1",
        "--log-grep", "bios_backend=",
        "--log-grep", "bios phase:",
        "--watch", "loop=0x800C2298:4",
        "--expect", "loop>=0x80010000",
    ]
    return shared.main(args + list(sys.argv[1:] if argv is None else argv))


if __name__ == "__main__":
    sys.exit(main())
