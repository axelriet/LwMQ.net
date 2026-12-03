# SPDX-License-Identifier: MIT
"""Exchange multipart messages and raw buffers between Python and C# TCP peers."""

import argparse
import os
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path


def exchange(server_command, client_command, environment, name):
    with tempfile.TemporaryDirectory(prefix="lwmq-interop-") as folder:
        output_path = Path(folder) / "server.log"
        with output_path.open("w", encoding="utf-8") as output:
            server = subprocess.Popen(
                server_command, stdout=output, stderr=subprocess.STDOUT, env=environment
            )
            try:
                deadline = time.monotonic() + 15
                while "READY" not in output_path.read_text(encoding="utf-8"):
                    if server.poll() is not None or time.monotonic() >= deadline:
                        raise RuntimeError(
                            name
                            + ": server did not become ready.\n"
                            + output_path.read_text(encoding="utf-8")
                        )
                    time.sleep(0.02)
                client = subprocess.run(
                    client_command,
                    env=environment,
                    text=True,
                    capture_output=True,
                    timeout=45,
                    check=False,
                )
                code = server.wait(timeout=45)
                server_text = output_path.read_text(encoding="utf-8")
                if (
                    client.returncode
                    or code
                    or "PASS 16 exchanges" not in client.stdout
                    or "PASS 16 exchanges" not in server_text
                ):
                    raise RuntimeError(
                        f"{name}: client={client.returncode}, server={code}\n{client.stdout}\n{client.stderr}\n{server_text}"
                    )
            finally:
                if server.poll() is None:
                    server.terminate()
                    try:
                        server.wait(timeout=5)
                    except subprocess.TimeoutExpired:
                        server.kill()
                        server.wait(timeout=5)
    print("PASS " + name, flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__, add_help=False)
    parser.add_argument("-help", "-h", action="help")
    parser.add_argument("-csharp-executable", required=True, type=Path)
    parser.add_argument("-dll-directory", required=True, type=Path)
    parser.add_argument("-python", default=sys.executable)
    options = parser.parse_args()
    if not options.dll_directory.is_absolute() or not options.dll_directory.is_dir():
        parser.error("-dll-directory must be a trusted absolute native DLL directory")
    if not options.csharp_executable.is_file():
        parser.error("build the C# Release example executable first")
    root = Path(__file__).resolve().parents[1]
    environment = os.environ.copy()
    environment["LWMQ_DLL_DIR"] = str(options.dll_directory)
    environment["PYTHONUNBUFFERED"] = "1"
    # Use the checked-in projection during source-tree integration testing.
    environment["PYTHONPATH"] = str(root / "Python/src")
    python = [options.python, str(root.parent / "samples/Python/peer.py")]
    csharp = [str(options.csharp_executable.resolve()), "peer"]
    print("\nLwMQ cross-language TCP tests\n", flush=True)
    for mode in ("messages", "raw"):
        for server, client, name in (
            (python, csharp, "Python server / C# client"),
            (csharp, python, "C# server / Python client"),
        ):
            with socket.socket() as listener:
                listener.bind(("127.0.0.1", 0))
                uri = "tcp://127.0.0.1:" + str(listener.getsockname()[1])
            exchange(
                server + ["server", uri, mode],
                client + ["client", uri, mode],
                environment,
                name + " / " + mode,
            )
    print("\n4 passed; 0 failed.")


if __name__ == "__main__":
    main()
