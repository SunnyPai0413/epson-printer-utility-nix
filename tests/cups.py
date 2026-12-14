# SPDX-License-Identifier: GPL-2.0-or-later
"""Verify USB print delivery confirmation using real ecblp, production session code, and fault injection."""
import fcntl
import os
import pathlib
import signal
import subprocess
import sys
import time

exe, fixture, directory = sys.argv[1:]
root = pathlib.Path(directory)
root.mkdir(exist_ok=True)
fifo = root / "ecblp0"
if not fifo.exists():
    os.mkfifo(fifo, 0o660)
for name in ("operation.lock", "fifo.lock"):
    (root / name).touch(mode=0o660)
daemon = pathlib.Path(fixture).with_name("ecbd-fixture")
payload = bytes(range(256)) * 128
job = root / "print-data"
job.write_bytes(payload)
received = root / "usb-data"


def command(copies=1, stdin=False):
    args = [fixture, "1", "fixture-user", "fixture-title", str(copies), ""]
    if not stdin:
        args.append(str(job))
    return args


def start(mode):
    server = subprocess.Popen(
        [str(daemon), mode, str(received)],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    assert server.stdout.readline() == "ready\n"
    return server


def finish(server):
    try:
        return server.communicate(timeout=10)
    finally:
        if server.poll() is None:
            server.kill()
            server.communicate()


result = subprocess.run([exe, "--version"], capture_output=True, timeout=5)
assert result.returncode == 0 and b"1.3.1" in result.stderr, result
result = subprocess.run([fixture], capture_output=True, timeout=5)
assert result.returncode == 0 and f"direct ecblp:{fifo}".encode() in result.stdout

# Delivery requires confirmed writes and channel close; short writes resume only the suffix.
for mode in ("normal", "short", "busy"):
    for stdin in (False, True):
        server = start(mode)
        result = subprocess.run(
            command(copies=2, stdin=stdin),
            input=payload if stdin else None,
            capture_output=True,
            timeout=10,
        )
        finish(server)
        assert result.returncode == 0, (mode, result.stderr)
        assert received.read_bytes() == payload * (1 if stdin else 2), mode
        assert b"USB delivery confirmed" in result.stderr

# Offline or channel-open failure before any bytes are sent asks CUPS to retry later.
server = start("open-failure")
result = subprocess.run(command(), capture_output=True, timeout=10)
finish(server)
assert result.returncode == 6 and received.read_bytes() == b"", result
result = subprocess.run(command(), capture_output=True, timeout=5)
assert result.returncode == 6, result

# An active FIFO reader cannot spoof USB delivery confirmation.
reader = os.open(fifo, os.O_RDONLY | os.O_NONBLOCK)
try:
    result = subprocess.run(command(), capture_output=True, timeout=5)
    assert result.returncode == 6 and os.read(reader, len(payload)) == b"", result
finally:
    os.close(reader)

# Uncertain outcomes after transfer begins hold the job; never silently complete or replay.
for mode in ("usb-failure", "close-failure", "disconnect"):
    server = start(mode)
    result = subprocess.run(command(), capture_output=True, timeout=10)
    finish(server)
    assert result.returncode == 3 and b"holding job" in result.stderr, (mode, result)
    assert b"USB delivery confirmed" not in result.stderr
    assert payload.startswith(received.read_bytes()), mode

# Maintenance lock covers the entire transfer and final ACK; SIGTERM cancellation remains active.
server = start("normal")
with (root / "operation.lock").open("r+") as lock:
    fcntl.flock(lock, fcntl.LOCK_EX)
    child = subprocess.Popen(command(), stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    time.sleep(0.15)
    assert child.poll() is None and received.read_bytes() == b""
    fcntl.flock(lock, fcntl.LOCK_UN)
    _, stderr = child.communicate(timeout=10)
    assert child.returncode == 0, stderr
finish(server)

server = start("slow")
child = subprocess.Popen(command(), stdout=subprocess.PIPE, stderr=subprocess.PIPE)
time.sleep(0.2)
assert child.poll() is None, "must not succeed before USB ACK"
child.terminate()
child.communicate(timeout=3)
assert child.returncode == -signal.SIGTERM
finish(server)
print("USB transport: delivery, short writes, backpressure, offline, lost ACK, failure, locks, cancellation passed")
