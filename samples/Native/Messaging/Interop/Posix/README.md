# POSIX interoperability proof of concept

`lwmq-posix-peer` is a small C program for Linux and other POSIX systems. It
exchanges messages with an LwMQ message channel on Windows. It shows that a
peer written from the published wire formats can connect to an LwMQ endpoint,
decode its messages, and send messages that LwMQ decodes.

Use the sample as a minimal proof of concept and as source for an
application-specific peer. The LwMQ runtime, queue APIs, Locator, and Switch
run on Windows. The sample uses one blocking socket peer and implements
the wire-level message exchange. See the [Linux interoperability guide](../../../../../docs/guide/linux-interop.rst)
for deployment diagrams and a Windows switch bridge.

## Scope

Implemented:

- `tcp://`: connection preamble and per-buffer frame header, as a client or
  as a server that accepts one connection.
- `udp://`: datagram trailer, HELLO and HELLO_ACK handshake, HEARTBEAT, BYE,
  and the peer timeout, as a client or as a server with one client.
- `vsock://` (Linux): `AF_VSOCK` stream with the Hyper-V socket preamble and
  frame header. The LwMQ peer uses `hvsocket://`.
- Message encoding and decoding: single-frame messages, messages with zero or
  several frames, frame timestamps, several messages in one transport buffer,
  and control segments, which the decoder skips.

Execution model and scope:

- One thread, blocking sockets, and one explicitly addressed peer.
- A finite message request/reply exchange; the program exits after the
  exchange or when its connection closes or fails.
- TCP, UDP, and Hyper-V-framed Linux VSOCK streams. Other protocols and
  automatic reconnection are outside the sample subset.
- Message frames and timestamps. Raw channels, queue APIs, barriers, the
  Locator, and the Switch belong to the Windows runtime.
- UDP handshake and liveness controls, with no retransmission of lost
  application data. The sample supplies no performance-tuned data path.

Linux VSOCK needs the transport driver for its hypervisor. The Hyper-V
`hv_sock` driver maps VSOCK ports to Windows Hyper-V socket service GUIDs.
Host service registration and endpoint permissions apply.

The `tcp://`, `udp://`, and `vsock://` pairs below were run in both roles
between Ubuntu 24.04 in WSL 2 and the Windows `SwitchMessages` sample.

## Files

| File | Content |
| --- | --- |
| `lwmq-wire.h` | Wire constants, little-endian helpers, stream preamble and frame header, UDP trailer, message encoder and decoder. Plain C99, C library only. |
| `lwmq-posix-peer.c` | The program: sockets, handshakes, and the request/reply exchange. |
| `Makefile` | Builds `lwmq-posix-peer`. |

The layouts are specified in
[wire-format](../../../../../docs/transports/wire-format.rst) and
[transport-protocols](../../../../../docs/transports/transport-protocols.rst).

## Build

In `samples/LwMQ.Samples.sln`, the **Native / Messaging / Interop / Posix**
solution folder groups these files, the interoperability guide, and the
MIT license. Build the peer on Linux:

```sh
make
```

or

```sh
cc -std=c99 -O2 -Wall -Wextra -o lwmq-posix-peer lwmq-posix-peer.c
```

The build needs a C99 compiler and the C library. `vsock://` needs the Linux
kernel headers (`linux/vm_sockets.h`), which the C development package of a
Linux distribution installs.

## The exchange

The Windows peer is the
[SwitchMessages](../../Advanced/SwitchMessages/SwitchMessages.cpp) sample. The
client sends 100 requests and the server replies to each one. A message has
two frames: a four-byte little-endian sequence number, and the text
`Switch message` with its terminator. Each frame has the sequence number as
its timestamp. Both programs verify every frame and timestamp, print one
result line, and return a nonzero exit code on failure.

```text
lwmq-posix-peer <server|client> <descriptor> [-count N] [-quiet]
```

| Descriptor | LwMQ descriptor of the peer |
| --- | --- |
| `tcp://address:port` | `tcp://address:port` |
| `udp://address:port` | `udp://address:port` |
| `vsock://cid:port` | `hvsocket://vm:port` |

A server can use `*` as its address for all IPv4 addresses. An IPv6 address
is in brackets. For `vsock://`, the context ID is `host` (the Windows host of
the VM), `any` (a server), or a number.

`-count N` sets the number of request/reply messages. `SwitchMessages`
exchanges 100, which is the default. `-quiet` prints the result only. Without
it, the program prints every message it sends and receives:

```text
Received: 2 frames; [0] 4 bytes, timestamp 1, 01 00 00 00; [1] 15 bytes, timestamp 1, "Switch message"
Sent    : 2 frames; [0] 4 bytes, timestamp 1, 01 00 00 00; [1] 15 bytes, timestamp 1, "Switch message"
```

Start the server first. A TCP or VSock client retries its connection for 30
seconds, and a UDP client repeats HELLO for 30 seconds.

`SwitchMessages` uses 256-byte transport buffers. A stream peer learns that
capacity from the preamble. UDP has no negotiation: keep each encoded message
within the buffer size of the LwMQ endpoint.

## Linux in WSL 2

WSL 2 with NAT networking gives the Linux VM its own address. Get it with
`hostname -I` in Linux. Get the address of the Windows host with
`ip route show default`.

Linux server, Windows client:

```text
Linux:    ./lwmq-posix-peer server tcp://*:5555
Windows:  SwitchMessages client tcp://172.29.154.244:5555
```

Windows server, Linux client:

```text
Windows:  SwitchMessages server tcp://*:5555
Linux:    ./lwmq-posix-peer client tcp://172.29.144.1:5555
```

Use `udp://` in place of `tcp://` for the UDP pair. Replace the addresses
with the ones of your system.

Permit the server port in the applicable firewall. Windows host inbound
rules protect a Windows listener; Hyper-V firewall policy can also govern
the WSL VM. Select the rule direction for the actual protected endpoint.
Creating or changing those protected policies requires elevated PowerShell
(Run as administrator). Scope rules to the required protocol, port, and
remote address. See [Microsoft's WSL networking guide](https://learn.microsoft.com/en-us/windows/wsl/networking).

With mirrored networking, both sides can use `127.0.0.1`.

WSL 2 also supports the `vsock://` pair, which uses no IP network and no
firewall rule. Register the service ID of the port on Windows as described
in the Hyper-V section below. The Windows descriptor names the ID of the WSL
VM: get it with `wslinfo --vm-id` in Linux. The `children` and `*` listener
forms do not accept connections from the WSL VM.

```text
Windows:  SwitchMessages server hvsocket://3faca62f-5942-4ac9-95bb-4f685a02ef2d:5000
Linux:    ./lwmq-posix-peer client vsock://host:5000
```

```text
Linux:    ./lwmq-posix-peer server vsock://any:5000
Windows:  SwitchMessages client hvsocket://3faca62f-5942-4ac9-95bb-4f685a02ef2d:5000
```

Read the VM ID again after the WSL VM restarts.

## Linux machine on a network

Use the address of the server machine in both descriptors.

```text
Windows:  SwitchMessages server udp://*:5555
Linux:    ./lwmq-posix-peer client udp://windows-host:5555
```

```text
Linux:    ./lwmq-posix-peer server tcp://*:5555
Windows:  SwitchMessages client tcp://linux-host:5555
```

Allow the port in the firewall of the machine that runs the server. On
Windows, adding an inbound rule requires an elevated process.

## Linux VM on a Windows Hyper-V host

Use `tcp://` or `udp://` over the virtual network as in the previous section,
or use a Hyper-V socket, which needs no network adapter in the VM.

Linux exposes Hyper-V sockets as `AF_VSOCK` (the `hv_sock` kernel module). A
VSock port maps to a Hyper-V service ID: port 5000 is service
`00001388-facb-11e6-bd58-64006a7986d3`. Register that service ID on the host
once. The key is under protected `HKLM` settings: use an elevated prompt (Run
as administrator).

```text
reg add "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Virtualization\GuestCommunicationServices\00001388-facb-11e6-bd58-64006a7986d3" /v ElementName /t REG_SZ /d "LwMQ interop (port 5000)"
```

Guest client, host server:

```text
Windows host:  SwitchMessages server hvsocket://children:5000
Linux guest:   ./lwmq-posix-peer client vsock://host:5000
```

Host client, guest server (use the GUID of the VM):

```text
Linux guest:   ./lwmq-posix-peer server vsock://any:5000
Windows host:  SwitchMessages client hvsocket://<vm-guid>:5000
```

See [hvsocket](../../../../../docs/transports/hvsocket.rst) for the descriptor
forms and the access requirements.

## Windows VM on a Linux host

Use `tcp://` or `udp://` over the virtual network of the hypervisor, with the
commands of the network section. The sample's VSOCK mode uses Hyper-V
framing and the Linux Hyper-V transport. TCP or UDP supplies the path
between a Linux host and a Windows guest on another hypervisor.

## Limits

- UDP can lose, duplicate, or reorder datagrams. The exchange stops with an
  error when a request or a reply is lost.
- The program accepts transport buffers of up to 65,536 bytes and messages of
  up to 16 frames.
- UDP and TCP do not encrypt traffic or authenticate the peer. Use a
  controlled network and apply endpoint access policy.

## License

First-party sample source is covered by the [samples MIT license](../../../../LICENSE).
The Windows runtime and SDK retain their separate proprietary license terms.
