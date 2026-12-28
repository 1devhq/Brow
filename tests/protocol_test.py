import json
import subprocess
import sys

p = subprocess.Popen([sys.argv[1]], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
def send(message):
    p.stdin.write(json.dumps(message) + "\n")
    p.stdin.flush()
    return json.loads(p.stdout.readline())
assert send({"op":"hello","id":1})["id"] == 1
snap=send({"op":"snapshot"})
assert snap["rev"] == 0
result=send({"op":"batch","expected_rev":0,"calls":[{"action":"workspace.rename","params":{"name":"Agent workspace"}},{"action":"demo.run"}]})
assert result["ok"] and result["rev"] == 1
assert any(n["id"]=="workspace.name" and n["value"]=="Agent workspace" for n in result["nodes"]["changed"])
preview=send({"op":"invoke","expected_rev":1,"preview":True,"call":{"action":"demo.run"}})
assert preview["kind"]=="preview"
assert send({"op":"snapshot"})["rev"]==1
assert send({"op":"invoke","expected_rev":0,"call":{"action":"demo.run"}})["error"]["code"]=="STALE_REVISION"
assert not send({"op":"invoke","expected_rev":1,"call":{"action":"demo.external"}})["ok"]
p.stdin.write("x"*65537+"\n");p.stdin.flush()
assert json.loads(p.stdout.readline())["error"]["code"]=="FRAME_TOO_LARGE"
p.stdin.write('{"op":"snapshot","x":'+'['*100+'0'+']'*100+'}\n');p.stdin.flush()
assert json.loads(p.stdout.readline())["error"]["code"]=="INVALID_JSON"
assert send({"op":"snapshot"})["ok"]
p.stdin.close()
assert p.wait(timeout=3)==0
print("Agent JSONL end-to-end passed")
