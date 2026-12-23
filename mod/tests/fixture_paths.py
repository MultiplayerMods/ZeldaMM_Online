import json
import os
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PROJECT = ROOT.parent
GAME_CODE = PROJECT / json.loads((PROJECT / "game.json").read_text(encoding="utf-8"))["gameCode"]
# ModRelay as tools/build.py finds it: MODRELAY_SDK, else beside the repository or a parent.
SDK = Path(os.environ["MODRELAY_SDK"]) if os.environ.get("MODRELAY_SDK") else next(
    p / "ModRelay" for p in PROJECT.parents if (p / "ModRelay/include/modrelay").is_dir())
sys.path[:0] = [str(ROOT / "build/test-deps"), str(SDK / "backends/3ds")]
from patch import read_ips  # noqa: E402  (re-exported for the tests)
