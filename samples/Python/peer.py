# SPDX-License-Identifier: MIT
"""Two-process peer, also used by the cross-language integration test."""

import sys

from lwmq.messaging import (
    Channel,
    ChannelType,
    Message,
    Role,
    Runtime,
    TransportOptions,
)

SCHEMES = "inproc, ipc, alpc, npipe, unix, tcp, tcp+rio, tls, tls+rio, ws, wss, udp, udp+rio, mudp, mudp+rio, pgm, xdp, hvsocket, rdma, quic, lldp"


def main():
    print("\nLwMQ Python peer example\n", flush=True)
    if (
        len(sys.argv) != 4
        or sys.argv[1] not in ("server", "client")
        or sys.argv[3] not in ("messages", "raw")
    ):
        print("Usage: peer.py server|client scheme://uri messages|raw")
        print("Schemes:", SCHEMES)
        print(
            "Peers must use compatible protocols, matching buffers, and required transport configuration."
        )
        print("The inproc scheme is restricted to one process and message channels.")
        return 2
    server, uri, raw = sys.argv[1] == "server", sys.argv[2], sys.argv[3] == "raw"
    with (
        Runtime() as runtime,
        Channel(
            runtime, ChannelType.RAW_ONE_TO_ONE if raw else ChannelType.ONE_TO_ONE
        ) as channel,
    ):
        options = (
            TransportOptions.in_process()
            if uri.startswith("inproc:")
            else TransportOptions(4096, 8, 8)
        )
        transport = channel.add_transport(uri, options)
        queue = None if raw else channel.add_sender()
        channel.open(Role.SERVER if server else Role.CLIENT, receive=not raw)
        print("READY", flush=True)
        for index in range(16):
            payload = index.to_bytes(4, "little") + bytes(range(256)) * 4
            if not server:
                if raw:
                    with transport.get_buffer(10) as output:
                        output.write(payload)
                        output.send()
                else:
                    with Message(runtime) as message:
                        message.append(payload, 42)
                        message.append(b"frame two")
                        queue.post(message)
            if raw:
                with transport.receive_buffer(10) as received:
                    value = received.read()
            else:
                received = channel.receive(10)
                if (
                    len(received.frames) != 2
                    or received.frames[0].timestamp != 42
                    or received.frames[1].data != b"frame two"
                ):
                    raise RuntimeError("The peer returned different message metadata.")
                value = received.frames[0].data
            if value != payload:
                raise RuntimeError("The peer returned different payload bytes.")
            if server:
                if raw:
                    with transport.get_buffer(10) as output:
                        output.write(value)
                        output.send()
                else:
                    with received.to_message(runtime) as message:
                        queue.post(message)
        channel.flush(10)
        print("PASS 16 exchanges", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
