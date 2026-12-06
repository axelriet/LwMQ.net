# SPDX-License-Identifier: MIT
"""Send a sample message or collect decoded messages from an LmqSwitch tap."""

import argparse

from lwmq.messaging import Channel, Direction, Message, Role, Runtime, TransportOptions

BUFFER_SIZE = 4096
BUFFER_COUNT = 8


def main():
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("-send", metavar="URI", help="connect to a switch ingress")
    mode.add_argument("-receive", metavar="URI", help="listen for message copies")
    parser.add_argument("-bytes", type=int, default=16, help="size of the payload frame")
    parser.add_argument("-count", type=int, default=1, help="messages to receive")
    args = parser.parse_args()
    if not 1 <= args.bytes <= 2048:
        parser.error("-bytes must be from 1 through 2048")
    if args.count < 1:
        parser.error("-count must be positive")

    print("\nLwMQ switch tap example\n", flush=True)
    with Runtime() as runtime, Channel(runtime) as channel:
        if args.send:
            channel.add_transport(
                args.send, TransportOptions(BUFFER_SIZE, BUFFER_COUNT, 0, Direction.SEND)
            )
            sender = channel.add_sender()
            channel.open(Role.CLIENT, receive=False)
            with Message(runtime) as message:
                message.append(b"switch sample")
                message.append(b"x" * args.bytes)
                sender.post(message)
            channel.flush(10)
        else:
            channel.add_transport(
                args.receive, TransportOptions(BUFFER_SIZE, 0, BUFFER_COUNT, Direction.RECEIVE)
            )
            channel.open(Role.SERVER)
            print("Listening", flush=True)
            for _ in range(args.count):
                message = channel.receive(30)
                sizes = [len(frame.data) for frame in message.frames]
                print(f"Message frame sizes in bytes: {sizes}", flush=True)


if __name__ == "__main__":
    main()
