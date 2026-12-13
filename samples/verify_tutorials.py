# SPDX-License-Identifier: MIT
"""Run the LwMQ tutorial checks against the configured Windows runtime."""

import argparse
import ctypes
import os
import socket
import subprocess
import sys
from pathlib import Path

SAMPLES = Path(__file__).resolve().parent
CORE_CASES = (
    (
        "MultipartMessages",
        (),
        (
            "Message 1: 2 frames, 42 payload bytes.",
            "Message 2: 2 frames, 42 payload bytes.",
        ),
    ),
    (
        "BoundedReceiveQueues",
        ("-capacity", "3", "-burst", "8"),
        ("kept 6 to 8 (3 of 8)", "kept 1 to 3 (3 of 8)", "kept 1 to 8 (8 of 8)"),
    ),
    (
        "CacheCallbacks",
        (),
        ("9 fills and 1 addition entered the cache. 10 write-backs left it.",),
    ),
    (
        "CallbackBarriers",
        (),
        (
            "the event was set after 1-3",
            "4-6 were held until the approval event was set.",
            "4-6 were sent after it returned.",
            "it ran in the alertable wait.",
            "ran on pool thread",
            "the wait barrier with the same tag replaced the callback barrier",
        ),
    ),
    (
        "BarrierPhases",
        (),
        (
            "Sending is paused for the channel.",
            "Neither queue has sent through the gate.",
            "both approved messages received and verified.",
        ),
    ),
    ("ExpiringCache", (), ("The entry expired. A cache miss is an expected result.",)),
    (
        "CompressionRoundTrip",
        (),
        ("LZ4:", "DEFLATE:", "4096 bytes, contents verified."),
    ),
    (
        "AuthenticatedPayload",
        (),
        ("Authentication succeeded.", "Modified payload rejected."),
    ),
)


def native_program(bin_dir, name):
    path = bin_dir / name / "x64" / "Release" / f"{name}.exe"
    if not path.is_file():
        raise FileNotFoundError(f"Build the x64 Release sample: {path}")
    return path


def verify_output(name, status, stdout, stderr, expected):
    missing = [line for line in expected if line not in stdout]
    if status or missing:
        raise RuntimeError(
            f"{name}: exit code {status}; missing expected output: {missing}\n"
            f"{stdout}{stderr}"
        )
    print(f"PASS {name}", flush=True)


def run_sample(name, command, expected):
    result = subprocess.run(
        command,
        stdin=subprocess.DEVNULL,
        capture_output=True,
        text=True,
        errors="replace",
        timeout=30,
        check=False,
    )
    verify_output(name, result.returncode, result.stdout, result.stderr, expected)


def run_core(bin_dir):
    for name, args, expected in CORE_CASES:
        run_sample(name, [native_program(bin_dir, name), *args], expected)
    run_sample(
        "Python messages",
        [sys.executable, SAMPLES / "Python" / "messages.py"],
        ("image-viewer 42\nshow image 42 0",),
    )
    run_sample(
        "Python barrier timers",
        [sys.executable, SAMPLES / "Python" / "barrier_timer.py"],
        (
            "One-shot timer: two messages verified after release.",
            "Periodic timer: two batches verified in order.",
        ),
    )


def run_barrier_labs():
    for script, expected in (
        ("barrier_gpu.py", (
            "PASS GPU readback, frame notification, and peer slot release verified.",
            "PASS timeout released status while the GPU fence was still pending.",
        )),
        ("barrier_file_io.py", (
            "PASS progress continued and the completion record followed a verified write.",
            "PASS access denied reached the control path without a completion record.",
        )),
        ("barrier_checkpoint.py", (
            "PASS stale and duplicate replies were rejected while control traffic flowed.",
            "PASS both worker processes recorded epoch 2 after the checkpoint and release.",
        )),
    ):
        run_sample(script, [sys.executable, SAMPLES / "Python" / script], expected)


def check_firewall_notifications():
    command = (
        "$ErrorActionPreference = 'Stop'; "
        "if (Get-NetFirewallProfile | "
        "Where-Object { $_.Enabled -and $_.NotifyOnListen }) { exit 2 }"
    )
    result = subprocess.run(
        ["powershell.exe", "-NoProfile", "-NonInteractive", "-Command", command],
        stdin=subprocess.DEVNULL,
        capture_output=True,
        text=True,
        errors="replace",
        timeout=15,
        check=False,
    )
    if result.returncode == 2:
        raise RuntimeError("Use a lab with firewall listener notifications disabled.")
    if result.returncode:
        raise RuntimeError(f"Could not check firewall notification policy.\n{result.stderr}")


def loopback_port():
    with socket.socket() as reservation:
        reservation.bind(("127.0.0.1", 0))
        return reservation.getsockname()[1]


def run_loopback():
    check_firewall_notifications()
    uri = f"tcp://127.0.0.1:{loopback_port()}"
    peer = [sys.executable, SAMPLES / "Python" / "peer.py"]
    with subprocess.Popen(
        [*peer, "server", uri, "messages"],
        stdin=subprocess.DEVNULL,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        errors="replace",
    ) as server:
        try:
            run_sample(
                "TCP peer client",
                [*peer, "client", uri, "messages"],
                ("READY", "PASS 16 exchanges"),
            )
            stdout, stderr = server.communicate(timeout=15)
            verify_output(
                "TCP peer server",
                server.returncode,
                stdout,
                stderr,
                ("READY", "PASS 16 exchanges"),
            )
        finally:
            if server.poll() is None:
                server.kill()
                server.communicate()


def main():
    parser = argparse.ArgumentParser(description=__doc__, add_help=False)
    parser.add_argument("-help", action="help", help="show this help message")
    parser.add_argument("-bin", type=Path, default=SAMPLES / "bin", help="sample output root")
    parser.add_argument(
        "-suite", choices=("core", "loopback", "all", "barrier-labs"), default="core"
    )
    args = parser.parse_args()
    if os.name != "nt":
        parser.error("These checks need the Windows LwMQ runtime.")

    # Child test processes inherit the error mode.
    ctypes.windll.kernel32.SetErrorMode(0x8003)
    print(f"\nLwMQ tutorial verification ({args.suite})\n", flush=True)
    try:
        if args.suite in ("core", "all"):
            run_core(args.bin.resolve())
        if args.suite in ("loopback", "all"):
            run_loopback()
        if args.suite == "barrier-labs":
            run_barrier_labs()
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as exc:
        print(exc, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
