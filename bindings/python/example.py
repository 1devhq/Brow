from pathlib import Path
from brow import App

project = (Path(__file__).resolve().parents[2] / "examples/projects/host.brow.json").read_text(encoding="utf-8")
with App(project, callbacks={"double": lambda state, params: {"count": state["count"] * 2 + 1}}) as app:
    raise SystemExit(app.run())
