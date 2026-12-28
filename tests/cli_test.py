import json
import pathlib
import subprocess
import sys
import tempfile

cli = pathlib.Path(sys.argv[1]).resolve()


def run(*args, code=0):
    p = subprocess.run([str(cli), *map(str, args)], capture_output=True, text=True)
    assert p.returncode == code, (args, p.returncode, p.stdout, p.stderr)
    return p.stdout


with tempfile.TemporaryDirectory() as temp:
    path = pathlib.Path(temp) / "My Brow Project"
    run("new", path)
    file = path / "brow.json"
    assert file.is_file()
    run("new", path, code=1)
    assert "Valid:" in run("validate", file)
    snap = json.loads(run("inspect", file))
    assert snap["ok"] and len(snap["nodes"]) == 6
    assert json.loads(run("invoke", file, "increment"))["ok"]
    assert json.loads(run("invoke", file, "increment", "--preview"))["kind"] == "preview"
    assert not json.loads(run("invoke", file, "unknown", code=2))["ok"]
    file.write_text('{"version": 1, "version": 1}', encoding="utf8")
    run("validate", file, code=1)
print("CLI project workflow: PASS")
