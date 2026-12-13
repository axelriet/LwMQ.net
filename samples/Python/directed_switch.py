# SPDX-License-Identifier: MIT
"""Resolve an IPC request and reply across six directory nodes and four switches."""

import argparse
import ctypes as C
import os
import secrets
import struct
import subprocess
import tempfile
import time
from contextlib import ExitStack
from pathlib import Path
from uuid import UUID, uuid4

from lwmq import raw
from lwmq._core import LwMQError, check, wide
from lwmq.messaging import Channel, ChannelType, Role, Runtime, TransportOptions

REALMS = ("ContainerA", "VmA", "HostA", "HostB", "VmB", "ContainerB")
CAPACITY = 65_536
WAIT = 15.0
ENVELOPE = struct.Struct("<IIII16s16sII")
VERSION = 1
ROLE_RUN = subprocess.CREATE_NO_WINDOW


def native_guid(value):
    return raw.GUID.from_buffer_copy(value.bytes_le)


def braced(value):
    return "{" + str(value) + "}"


def named_pipe():
    return "npipe://lwmq-routing-" + uuid4().hex


def start_role(stack, directory, name, program, arguments):
    log = stack.enter_context((directory / (name + ".log")).open("wb"))
    process = stack.enter_context(subprocess.Popen(
        [str(program), *arguments],
        stdin=subprocess.DEVNULL,
        stdout=log,
        stderr=subprocess.STDOUT,
        creationflags=ROLE_RUN,
    ))

    def stop():
        if process.poll() is None:
            process.terminate()
        process.wait(timeout=10)

    stack.callback(stop)
    return process


def retry_startup(operation, transient, processes):
    deadline = time.monotonic() + WAIT
    while True:
        for label, process in processes.items():
            code = process.poll()
            if code is not None:
                raise RuntimeError(f"{label} exited early with code {code}")
        try:
            return operation()
        except LwMQError as error:
            if error.hresult not in transient or time.monotonic() >= deadline:
                raise
        time.sleep(0.05)


def connect_locator(stack, library, endpoint, mesh, processes):
    locator = raw.LMQ_LOCATOR()
    retry_startup(
        lambda: check(library.LmqLocatorConnectNamespace(
            wide(endpoint), C.byref(mesh), 500, None, C.byref(locator)
        )),
        {0x800706BA, 0x800706BE, 0x800706D9},
        processes,
    )
    stack.callback(lambda: check(library.LmqLocatorClose(C.byref(locator))))
    identity = raw.LMQ_LOCATOR_NODE_INFO()
    check(library.LmqLocatorGetNodeInfo(locator, C.byref(identity), None))
    return locator, identity


def register_link(library, locator, link_id, neighbor):
    link = raw.LMQ_LOCATOR_LINK_INFO()
    link.LinkId = native_guid(link_id)
    link.DestinationNodeId = native_guid(neighbor)
    link.Generation = 1
    link.Cost = 1
    link.Flags = raw.LMQ_LOCATOR_LINK_SEND | raw.LMQ_LOCATOR_LINK_RELIABLE
    link.MaximumPayloadBytes = CAPACITY
    registration = raw.GUID()
    check(library.LmqLocatorRegisterLink(locator, C.byref(link), C.byref(registration)))


def register_service(library, locator, address):
    service = raw.LMQ_LOCATOR_SERVICE_INFO()
    service.ServiceId = native_guid(uuid4())
    service.InstanceId = native_guid(uuid4())
    service.State = raw.LMQ_LOCATOR_STATE_READY
    service.MaximumPayloadBytes = CAPACITY
    endpoint = wide(address)
    service.Endpoint[:len(endpoint)] = endpoint
    registration = raw.GUID()
    check(library.LmqLocatorRegisterService(locator, C.byref(service), C.byref(registration)))
    return service


def resolve_route(stack, library, locator, service, reply, processes):
    options = raw.LMQ_LOCATOR_ROUTE_OPTIONS()
    options.Size = C.sizeof(options)
    options.Flags = raw.LMQ_LOCATOR_ROUTE_REQUIRE_REPLY | raw.LMQ_LOCATOR_ROUTE_REQUIRE_RELIABLE
    options.RequiredState = raw.LMQ_LOCATOR_STATE_READY
    options.ReplyServiceId = reply.ServiceId
    options.ReplyInstanceId = reply.InstanceId
    route = raw.LMQ_ROUTE()
    retry_startup(
        lambda: check(library.LmqLocatorResolveRoute(
            locator, C.byref(service.ServiceId), None, C.byref(options), C.byref(route)
        )),
        {0x80070490, 0x800704CF},
        processes,
    )
    stack.callback(lambda: check(library.LmqRouteClose(C.byref(route))))
    return route


def write_packet(library, route, message_id, correlation_id, payload):
    encoded = C.create_string_buffer(CAPACITY)
    size = C.c_ulong()
    correlation = C.byref(native_guid(correlation_id)) if correlation_id else None
    check(library.LmqRouteWriteEnvelope(
        route, int(correlation_id is not None), C.byref(native_guid(message_id)),
        correlation, encoded, CAPACITY, C.byref(size)
    ))
    # The locator writes the envelope with the first hop index already set.
    return encoded.raw[:size.value] + payload


def read_packet(stack, library, packet, destination, correlation_id):
    if len(packet) < ENVELOPE.size:
        raise ValueError("The routing envelope is truncated.")
    _, version, offset, _, _, _, position, reserved = ENVELOPE.unpack_from(packet)
    if version != VERSION or reserved != 0 or not ENVELOPE.size <= offset <= len(packet):
        raise ValueError("Unexpected routing envelope version, size, or reserved field.")

    # The locator parses the route and checks both path records.
    data = C.create_string_buffer(bytes(packet), len(packet))
    route = raw.LMQ_ROUTE()
    message_id, correlation = raw.GUID(), raw.GUID()
    reply, payload_start = C.c_int(), C.c_ulong()
    check(library.LmqRouteParseEnvelope(
        data, len(packet), C.byref(route), C.byref(reply), C.byref(message_id),
        C.byref(correlation), C.byref(payload_start)
    ))
    stack.callback(lambda: check(library.LmqRouteClose(C.byref(route))))
    info = raw.LMQ_ROUTE_INFO()
    check(library.LmqRouteGetInfo(route, C.byref(info)))
    count = info.ReplyHopCount if reply.value else info.ForwardHopCount
    terminal = info.SourceNodeId if reply.value else info.DestinationNodeId
    expected_correlation = correlation_id.bytes_le if correlation_id else bytes(16)
    if (
        count != len(REALMS) or position != count - 1 or bytes(terminal) != destination.bytes_le
        or bool(reply.value) != bool(correlation_id) or bytes(correlation) != expected_correlation
    ):
        raise ValueError("The route, hop index, or correlation GUID does not match.")
    return route, UUID(bytes_le=bytes(message_id)), bytes(packet[payload_start.value:])


def open_peer(stack, runtime, address):
    channel = stack.enter_context(Channel(runtime, ChannelType.RAW_ONE_TO_ONE))
    transport = channel.add_transport(address, TransportOptions(CAPACITY, 8, 8))
    channel.open(Role.CLIENT, receive=False)
    return transport


def send(transport, data):
    with transport.get_buffer(WAIT) as buffer:
        buffer.write(data)
        buffer.send()


def receive(transport, timeout=WAIT):
    with transport.receive_buffer(timeout) as buffer:
        return buffer.read()


def run(library, locator_exe, switch_exe, work):
    nodes = [uuid4() for _ in REALMS]
    directory_links = [named_pipe() for _ in nodes[1:]]
    data_links = [named_pipe() for _ in nodes[1:]]
    mesh = uuid4()
    mesh_guid = native_guid(mesh)
    namespace = "Directed." + uuid4().hex
    key = work / "mesh.key"
    key.write_bytes(secrets.token_bytes(32))
    processes = {}
    edges = {}

    with ExitStack() as stack:
        runtime = stack.enter_context(Runtime(library))
        for index, label in enumerate(REALMS):
            arguments = [
                "-endpoint", namespace + "." + label, "-node", str(nodes[index]),
                "-state", str(work / (label + ".state")), "-namespace", str(mesh), "-keyfile", str(key),
            ]
            if index > 0:
                arguments += ["-listen", directory_links[index - 1]]
            if index < len(nodes) - 1:
                arguments += ["-peer", directory_links[index]]
            name = label + "-locator"
            processes[name] = start_role(stack, work, name, locator_exe, arguments)

        directory = [
            connect_locator(stack, library, namespace + "." + label, mesh_guid, processes)
            for label in REALMS
        ]
        for index, (connection, _) in enumerate(directory):
            for neighbor in (index - 1, index + 1):
                if 0 <= neighbor < len(nodes):
                    link_id = uuid4()
                    edges[index, neighbor] = link_id
                    register_link(library, connection, link_id, nodes[neighbor])

        observer_address = named_pipe()
        for index in range(1, len(nodes) - 1):
            _, identity = directory[index]
            arguments = [
                "-directed", braced(nodes[index]), braced(mesh),
                braced(UUID(bytes_le=bytes(identity.IncarnationId))), str(identity.Epoch),
                "-listen", braced(nodes[index - 1]), braced(edges[index, index - 1]), "1", data_links[index - 1],
                "-connect" if index < len(nodes) - 2 else "-listen",
                braced(nodes[index + 1]), braced(edges[index, index + 1]), "1", data_links[index],
            ]
            if REALMS[index] == "HostA":
                arguments += ["-listen", braced(uuid4()), braced(uuid4()), "1", observer_address]
            name = REALMS[index] + "-switch"
            processes[name] = start_role(stack, work, name, switch_exe, arguments)

        sender = open_peer(stack, runtime, data_links[0])
        receiver = open_peer(stack, runtime, data_links[-1])
        observer = open_peer(stack, runtime, observer_address)
        with observer.get_buffer(WAIT):
            # Acquire a buffer to confirm the unselected peer is connected.
            pass

        server_service = register_service(library, directory[-1][0], data_links[-1])
        reply_service = register_service(library, directory[0][0], data_links[0])
        route = resolve_route(stack, library, directory[0][0], server_service, reply_service, processes)
        print("Locator resolved a request path and a reply path across six nodes.")
        request = uuid4()
        send(sender, write_packet(library, route, request, None, b"check risk"))
        received, request_id, payload = read_packet(stack, library, receive(receiver), nodes[-1], None)
        if request_id != request or payload != b"check risk":
            raise ValueError("B received the wrong request.")
        send(receiver, write_packet(library, received, uuid4(), request_id, b"risk accepted"))
        _, _, payload = read_packet(stack, library, receive(sender), nodes[0], request)
        if payload != b"risk accepted":
            raise ValueError("A received the wrong reply.")
        try:
            receive(observer, 0.5)
        except LwMQError as error:
            if not error.is_timeout:
                raise
        else:
            raise ValueError("An unselected switch port received traffic.")
        print("B validated the request. A validated the correlated reply. The extra port received no data.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("-runtime", type=Path, help="Directory of a local build with the DLLs and tools.")
    options = parser.parse_args()
    if options.runtime:
        directory = options.runtime.resolve(strict=True)
        library = raw.NativeLibrary(directory)
        locator_exe = directory / "lwmq-locator-scenariohost.exe"
        switch_exe = directory / "lwmq-switch.exe"
    else:
        library = raw.NativeLibrary()
        locator_exe = Path(os.environ["ProgramFiles"]) / "LwMQ.SDK/tools/lwmq-locator-scenariohost.exe"
        switch_exe = Path(os.environ["SystemRoot"]) / "System32/LwMQ/lwmq-switch.exe"
    for executable in (locator_exe, switch_exe):
        if not executable.is_file():
            raise FileNotFoundError(executable)

    print("\nLwMQ directed switch example\n")
    with tempfile.TemporaryDirectory(prefix="lwmq-directed-sample-") as directory:
        work = Path(directory)
        try:
            run(library, locator_exe, switch_exe, work)
        except (OSError, ValueError, RuntimeError):
            for log in sorted(work.glob("*.log")):
                content = log.read_bytes()[-1500:].decode(errors="replace").strip()
                if content:
                    print(f"{log.name}\n{content}")
            raise


if __name__ == "__main__":
    main()
