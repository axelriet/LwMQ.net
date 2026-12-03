# SPDX-License-Identifier: MIT
"""Run with the LwMQ SDK and the Python projection."""

import socket

from lwmq.messaging import Channel, ChannelType, Role, Runtime, TransportOptions

print("\nLwMQ Python raw buffers example\n")
with socket.socket() as listener:
    listener.bind(("127.0.0.1", 0))
    uri = "tcp://127.0.0.1:" + str(listener.getsockname()[1])
with (
    Runtime() as runtime,
    Channel(runtime, ChannelType.RAW_ONE_TO_ONE) as a,
    Channel(runtime, ChannelType.RAW_ONE_TO_ONE) as b,
):
    options = TransportOptions(4096, 2, 2)
    server, client = a.add_transport(uri, options), b.add_transport(uri, options)
    a.open(Role.SERVER, receive=False)
    b.open(Role.CLIENT, receive=False)
    with client.get_buffer(5) as unused:
        pass  # Unused buffers return to their matching native pool.
    with client.get_buffer(5) as output:
        output.write(b"raw frame")
        output.send()
    with server.receive_buffer(5) as received:
        print(received.read().decode())
