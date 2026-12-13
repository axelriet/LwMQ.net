# SPDX-License-Identifier: MIT
"""Send one reading to the receive-only port in the MQTT gateway tutorial."""

import argparse

from lwmq.messaging import Channel, Direction, Message, Role, Runtime, TransportOptions


def main():
    parser = argparse.ArgumentParser(description=__doc__, add_help=False)
    parser.add_argument("-help", action="help", help="show this help message")
    parser.add_argument("-uri", default="tcp://127.0.0.1:5555", help="gateway input URI")
    args = parser.parse_args()

    print("\nLwMQ gateway publication example\n")
    options = TransportOptions(
        buffer_size=65536,
        send_buffers=8,
        receive_buffers=0,
        direction=Direction.SEND,
    )
    with Runtime() as runtime, Channel(runtime) as sender:
        sender.add_transport(args.uri, options)
        queue = sender.add_sender()
        sender.open(Role.CLIENT, receive=False)
        with Message(runtime) as reading:
            reading.append(b"temperature=23.5")
            queue.post(reading)
        sender.flush(5)
    print("LwMQ send queue drained. Check the MQTT subscriber for temperature=23.5.")


if __name__ == "__main__":
    main()
