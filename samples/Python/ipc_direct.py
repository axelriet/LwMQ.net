# SPDX-License-Identifier: MIT
"""Send IPC Direct messages between two processes with one or eight producers."""

import argparse
import struct
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from threading import Barrier
from uuid import uuid4

from lwmq.messaging import Channel, ChannelType, Role, Runtime

MESSAGES_PER_PRODUCER = 128
WAIT = 15.0


def produce(sender, producer, start=None):
    if start is not None:
        start.wait(WAIT)
    for sequence in range(MESSAGES_PER_PRODUCER):
        sender.write(struct.pack("<II", producer, sequence), WAIT)


def run(mode, endpoint):
    send = mode in ("-send", "-send-many")
    producers = 8 if mode.endswith("-many") else 1
    total = producers * MESSAGES_PER_PRODUCER

    with Runtime() as runtime, Channel(runtime, ChannelType.IPC_DIRECT_ONE_TO_ONE) as channel:
        channel.add_ipc_direct_transport(f"ipc+direct://{endpoint}", 8)
        senders = [channel.add_ipc_direct_sender() for _ in range(producers if send else 1)]
        channel.open(Role.CLIENT if send else Role.SERVER)

        if send:
            if producers == 1:
                produce(senders[0], 0)
            else:
                start = Barrier(producers)
                with ThreadPoolExecutor(max_workers=producers) as workers:
                    tasks = [
                        workers.submit(produce, sender, producer, start)
                        for producer, sender in enumerate(senders)
                    ]
                    for task in tasks:
                        task.result()
            def validate_reply(payload, _):
                if len(payload) != 4 or payload.unpack_from("<I") != (total,):
                    raise ValueError("The peer did not acknowledge the expected message count.")

            channel.visit_ipc_direct(validate_reply, WAIT)
            print(f"Acknowledged {total} messages from {producers} producer thread(s).")
        else:
            next_sequence = [0] * producers

            def validate(payload, _):
                if len(payload) != 8:
                    raise ValueError("Unexpected payload length.")
                producer, sequence = payload.unpack_from("<II")
                if (
                    producer >= producers
                    or next_sequence[producer] >= MESSAGES_PER_PRODUCER
                    or sequence != next_sequence[producer]
                ):
                    raise ValueError("Unexpected producer or sequence.")
                next_sequence[producer] += 1

            for _ in range(total):
                channel.visit_ipc_direct(validate, WAIT)
            senders[0].write(struct.pack("<I", total), WAIT)
            print(f"Validated {total} messages from {producers} producer thread(s).")


def run_pair(many: bool):
    """Start the receiver in a separate process and validate its exit status."""
    endpoint = f"lwmq-python-direct-{uuid4().hex}"
    receive = "-receive-many" if many else "-receive"
    send = "-send-many" if many else "-send"
    command = [sys.executable, str(Path(__file__).resolve()), receive, endpoint]

    print("\nLwMQ Python IPC Direct example\n", flush=True)
    with subprocess.Popen(command) as peer:
        try:
            run(send, endpoint)
            status = peer.wait(timeout=WAIT)
            if status != 0:
                raise RuntimeError(f"The IPC Direct receiver exited with code {status}.")
        finally:
            if peer.poll() is None:
                peer.kill()


def main():
    parser = argparse.ArgumentParser(description=__doc__, add_help=False)
    parser.add_argument("-help", "-h", action="help")
    modes = parser.add_mutually_exclusive_group(required=True)
    for mode in ("-send", "-receive", "-send-many", "-receive-many"):
        modes.add_argument(mode, dest="mode", action="store_const", const=mode)
    parser.add_argument("endpoint")
    options = parser.parse_args()
    print("\nLwMQ Python IPC Direct example\n")
    run(options.mode, options.endpoint)


if __name__ == "__main__":
    main()
