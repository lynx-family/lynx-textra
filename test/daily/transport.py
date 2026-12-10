#!/usr/bin/env python3
# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License Version 2.0 that can be found in the
# LICENSE file in the root directory of this source tree.
"""Serial JSON-lines transport to owned iOS-simulator/Android benchmark apps."""
import json
import queue
import shlex
import subprocess
import sys
import threading
import time
import uuid
from pathlib import Path


def call(argv, **kwargs):
    kwargs.setdefault("timeout", 10)
    if "input" not in kwargs:
        kwargs.setdefault("stdin", subprocess.DEVNULL)
    return subprocess.run(argv, check=True, capture_output=True, **kwargs).stdout


def ios_batch(device, package, requests, timeout, state):
    if "directory" not in state:
        root = call(
            ["xcrun", "simctl", "get_app_container", device, package, "data"], text=True
        ).strip()
        state["directory"] = Path(root) / "Documents"
    directory = state["directory"]
    directory.mkdir(exist_ok=True)
    output = directory / "response.jsonl"
    output.unlink(missing_ok=True)
    temporary = directory / ("request-" + uuid.uuid4().hex + ".tmp")
    temporary.write_text(json.dumps(dict(requests=requests)))
    temporary.replace(directory / "request.json")
    call(["xcrun", "simctl", "launch", device, package], text=True, timeout=30)
    offset = 0
    for request in requests:
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            if output.exists():
                with output.open() as stream:
                    stream.seek(offset)
                    line = stream.readline()
                    if line.endswith("\n"):
                        offset = stream.tell()
                        response = json.loads(line)
                        if response.get("request_id") != request["request_id"]:
                            raise ValueError("out-of-order iOS batch response")
                        yield response
                        break
            time.sleep(0.01)
        else:
            raise TimeoutError(
                "iOS batch case did not respond: " + request["case"]["id"]
            )


def android_batch(adb, device, package, requests, timeout):
    prefix = [adb, "-s", device]

    def shell(argv, **kwargs):
        return call(prefix + ["shell", shlex.join(argv)], **kwargs)

    shell(["am", "start", "-W", "-n", package + "/com.lynx.textra.perf.PerfActivity"])
    shell(["run-as", package, "sh", "-c", ": > files/response.jsonl"])
    shell(
        ["run-as", package, "sh", "-c", "cat > files/request.tmp"],
        input=json.dumps(dict(requests=requests)).encode(),
    )
    shell(["run-as", package, "mv", "files/request.tmp", "files/request.json"])
    # One live shell per batch replaces repeated adb start/run-as/cat calls.
    process = subprocess.Popen(
        prefix
        + [
            "shell",
            "-T",
            shlex.join(
                ["run-as", package, "tail", "-n", "+1", "-f", "files/response.jsonl"]
            ),
        ],
        stdout=subprocess.PIPE,
        stderr=sys.stderr,
        stdin=subprocess.DEVNULL,
        text=True,
        bufsize=1,
    )
    lines = queue.Queue()

    def read():
        for line in process.stdout:
            lines.put(line)
        lines.put(None)

    reader = threading.Thread(target=read, daemon=True)
    reader.start()
    try:
        for request in requests:
            try:
                line = lines.get(timeout=timeout)
            except queue.Empty:
                raise TimeoutError(
                    "Android batch case did not respond: " + request["case"]["id"]
                )
            if line is None:
                raise RuntimeError("Android batch stream exited " + str(process.poll()))
            response = json.loads(line)
            if response.get("request_id") != request["request_id"]:
                raise ValueError("out-of-order Android batch response")
            yield response
    finally:
        process.terminate()
        try:
            process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()
        reader.join(timeout=1)
        process.stdout.close()
