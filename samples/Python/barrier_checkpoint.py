# SPDX-License-Identifier: MIT
"""Coordinate two worker processes through independent IPC work and reply paths."""

import argparse
from contextlib import ExitStack
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
from uuid import uuid4

from lwmq.messaging import Channel, Role, Runtime

from barrier_lab_common import event, expect, expect_empty, post_barrier, receive, send, signal, wait


def channel(stack, runtime, endpoint, role):
    instance = stack.enter_context(Channel(runtime))
    instance.add_transport(endpoint)
    queue = instance.add_sender()
    instance.open(role)
    return instance, queue


def endpoints(name, worker):
    return (f"ipc://{name}-{worker}-work", f"ipc://{name}-{worker}-control")


def record(path, contents):
    with path.open("xb") as file:
        file.write(contents)
        file.flush()
        os.fsync(file.fileno())


def worker(name, identity, root):
    work_uri, control_uri = endpoints(name, identity)
    with Runtime() as runtime, ExitStack() as stack:
        work, _ = channel(stack, runtime, work_uri, Role.CLIENT)
        control, reply = channel(stack, runtime, control_uri, Role.CLIENT)
        send(runtime, reply, f"{identity}:ready".encode())
        expect(work, b"epoch:1")
        record(root / f"{identity}-1", b"epoch:1")
        if identity == "B":
            send(runtime, reply, b"B:committed:0")
            expect(control, b"probe")
            expect_empty(work)
            send(runtime, reply, b"B:held")
            expect(control, b"report:1")
        completion = f"{identity}:committed:1".encode()
        send(runtime, reply, completion)
        if identity == "A":
            send(runtime, reply, completion)
        expect(control, b"probe-release")
        expect_empty(work)
        send(runtime, reply, f"{identity}:waiting".encode())
        expect(work, b"epoch:2")
        record(root / f"{identity}-2", b"epoch:2")
        send(runtime, reply, f"{identity}:committed:2".encode())
        expect(control, b"stop")


def accept(replies, expected_identity, payload):
    expected = f"{expected_identity}:committed:1".encode()
    if payload != expected or expected_identity in replies:
        return False
    replies.add(expected_identity)
    return True


def stop_child(process):
    if process.poll() is None:
        process.kill()
        process.wait(timeout=5)


def coordinator(root):
    name = f"lwmq-epoch-{uuid4()}"
    workers = {}
    with Runtime() as runtime, ExitStack() as stack:
        for identity in ("A", "B"):
            reached = stack.enter_context(event())
            release = stack.enter_context(event())
            work_uri, control_uri = endpoints(name, identity)
            _, work = channel(stack, runtime, work_uri, Role.SERVER)
            control, reply = channel(stack, runtime, control_uri, Role.SERVER)
            process = subprocess.Popen(
                [sys.executable, __file__, "-worker", identity, "-name", name,
                 "-directory", str(root)],
                stdin=subprocess.DEVNULL,
            )
            stack.callback(stop_child, process)
            workers[identity] = (work, control, reply, reached, release, process)
        for identity, (work, control, _, reached, release, _) in workers.items():
            expect(control, f"{identity}:ready".encode())
            send(runtime, work, b"epoch:1")
            post_barrier(runtime, work, reached=reached, release=release)
            wait(reached)

        replies = set()
        control_a = workers["A"][1]
        if not accept(replies, "A", receive(control_a)):
            raise RuntimeError("Worker A did not confirm epoch 1.")
        duplicate = receive(control_a)
        if duplicate != b"A:committed:1" or accept(replies, "A", duplicate):
            raise RuntimeError("The duplicate reply check failed.")
        stale = receive(workers["B"][1])
        if stale != b"B:committed:0" or accept(replies, "B", stale):
            raise RuntimeError("The stale reply check failed.")
        send(runtime, workers["B"][2], b"probe")
        expect(workers["B"][1], b"B:held")
        expect_empty(workers["B"][1])
        if replies != {"A"} or (root / "coordinator-1").exists():
            raise RuntimeError("The checkpoint advanced with a missing reply.")
        print("PASS stale and duplicate replies were rejected while control traffic flowed.")

        send(runtime, workers["B"][2], b"report:1")
        if not accept(replies, "B", receive(workers["B"][1])) or replies != {"A", "B"}:
            raise RuntimeError("Epoch 1 needs a current reply from each worker.")
        for identity in replies:
            if (root / f"{identity}-1").read_bytes() != b"epoch:1":
                raise RuntimeError(f"Worker {identity} recorded the wrong epoch.")
        record(root / "coordinator-1", b"epoch:1:A,B")
        for identity, (work, control, reply, _, release, _) in workers.items():
            send(runtime, work, b"epoch:2")
            send(runtime, reply, b"probe-release")
            expect(control, f"{identity}:waiting".encode())
            signal(release)
        for identity, (_, control, reply, _, _, process) in workers.items():
            expect(control, f"{identity}:committed:2".encode())
            if (root / f"{identity}-2").read_bytes() != b"epoch:2":
                raise RuntimeError(f"Worker {identity} recorded the wrong next epoch.")
            send(runtime, reply, b"stop")
            if process.wait(timeout=5):
                raise RuntimeError(f"Worker {identity} failed.")
        if (root / "coordinator-1").read_bytes() != b"epoch:1:A,B":
            raise RuntimeError("The coordinator checkpoint does not match the participants.")
        print("PASS both worker processes recorded epoch 2 after the checkpoint and release.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("-worker", choices=("A", "B"))
    parser.add_argument("-name")
    parser.add_argument("-directory", type=Path)
    args = parser.parse_args()
    if args.worker:
        if not args.name or not args.directory:
            parser.error("Worker mode requires a test name and directory.")
        worker(args.name, args.worker, args.directory)
    else:
        print("\nLwMQ distributed checkpoint barrier lab\n")
        with TemporaryDirectory(prefix="lwmq-checkpoint-") as directory:
            coordinator(Path(directory))
