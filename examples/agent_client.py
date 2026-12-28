#!/usr/bin/env python3
"""Demonstration agent for the local Brow Studio socket."""
import argparse
import json
import socket

parser = argparse.ArgumentParser()
parser.add_argument("socket_path")
parser.add_argument("--rename", help="Set the local demonstration workspace name")
parser.add_argument("--run", action="store_true", help="Run the local sample action")
args = parser.parse_args()

with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as client:
    client.settimeout(5)
    client.connect(args.socket_path)
    stream = client.makefile("rwb")
    def call(request):
        stream.write(json.dumps(request).encode() + b"\n")
        stream.flush()
        response = json.loads(stream.readline(262145))
        print(json.dumps(response, indent=2))
        return response
    snapshot = call({"op": "snapshot"})
    if not snapshot["ok"]:
        raise SystemExit(1)
    calls = []
    if args.rename is not None:
        calls.append({"action": "workspace.rename", "params": {"name": args.rename}})
    if args.run:
        calls.append({"action": "demo.run"})
    if calls:
        result = call({"op": "batch", "expected_rev": snapshot["rev"], "calls": calls})
        if not result["ok"]:
            raise SystemExit(1)
