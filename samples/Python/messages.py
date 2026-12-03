# SPDX-License-Identifier: MIT
"""Run with the LwMQ SDK and the Python projection."""

import os

from lwmq.messaging import Channel, Direction, Message, Role, Runtime, TransportOptions

print("\nLwMQ Python messages example\n")
uri = "inproc://python-example-" + str(os.getpid())
with Runtime() as runtime, Channel(runtime) as receiver, Channel(runtime) as sender:
    receiver.add_transport(uri, TransportOptions.in_process(Direction.RECEIVE))
    sender.add_transport(uri, TransportOptions.in_process(Direction.SEND))
    queue = sender.add_sender()
    receiver.open(Role.SERVER)
    sender.open(Role.CLIENT, receive=False)
    with Message(runtime) as message:
        message.append(b"image-viewer", 42)
        message.append(b"show image 42")
        queue.post(message)
    sender.flush(5)
    for frame in receiver.receive(5).frames:
        print(frame.data.decode(), frame.timestamp)
