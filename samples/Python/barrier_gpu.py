# SPDX-License-Identifier: MIT
"""Release an LwMQ wait barrier from a Direct3D 12 GPU copy fence."""

import ctypes as C
from contextlib import ExitStack, contextmanager
from ctypes import wintypes as W
from uuid import UUID

from lwmq.messaging import Runtime

from barrier_lab_common import event, expect, expect_empty, local_path, post_barrier, send, wait

PTR = C.c_void_p
U32 = C.c_uint32
U64 = C.c_uint64
HR = C.c_int32
COPY = 3
HEAP_UPLOAD = 2
HEAP_READBACK = 3
GENERIC_READ = 0xAC3
COPY_DEST = 0x400
FEATURE_LEVEL_11_0 = 0xB000
PAYLOAD = b"GPU copy for frame 42"

DEVICE = "189819f1-1db6-4b57-be54-1821339b85f7"
QUEUE = "0ec870a6-5d7e-4c22-8cfc-5baae07616ed"
ALLOCATOR = "6102dee4-af59-4b09-b999-b44d73f09b24"
COMMAND_LIST = "5b160d0f-ac1b-4185-8ba8-b3ae42a5a455"
RESOURCE = "696442be-a72e-4059-bc79-5b5c98040fad"
FENCE = "0a753dcf-c4d8-4b91-adf6-be5a60d95a76"


class QueueDesc(C.Structure):
    _fields_ = [("type", U32), ("priority", C.c_int32), ("flags", U32), ("node", U32)]


class HeapProperties(C.Structure):
    _fields_ = [
        ("type", U32), ("page", U32), ("pool", U32), ("creation", U32), ("visible", U32),
    ]


class ResourceDesc(C.Structure):
    _fields_ = [
        ("dimension", U32), ("alignment", U64), ("width", U64),
        ("height", U32), ("depth", C.c_uint16), ("mips", C.c_uint16),
        ("format", U32), ("sample_count", U32), ("sample_quality", U32),
        ("layout", U32), ("flags", U32),
    ]


class Range(C.Structure):
    _fields_ = [("begin", C.c_size_t), ("end", C.c_size_t)]


def guid(value):
    return (C.c_ubyte * 16).from_buffer_copy(UUID(value).bytes_le)


def method(obj, slot, result, *arguments):
    vtable = C.cast(obj, C.POINTER(C.POINTER(PTR))).contents
    return C.WINFUNCTYPE(result, PTR, *arguments)(vtable[slot])


def check(status, operation):
    if status < 0:
        raise OSError(f"{operation} failed with HRESULT 0x{status & 0xFFFFFFFF:08X}.")


def call(obj, slot, operation, types, *args):
    check(method(obj, slot, HR, *types)(obj, *args), operation)


def adopt(stack, obj):
    stack.callback(method(obj, 2, W.ULONG), obj)  # IUnknown::Release
    return obj


def create(stack, obj, slot, operation, iid, types=(), args=()):
    result = PTR()
    call(obj, slot, operation, (*types, PTR, C.POINTER(PTR)),
         *args, C.byref(guid(iid)), C.byref(result))
    return adopt(stack, result)


def buffer(stack, device, heap, state):
    properties = HeapProperties(heap, 0, 0, 1, 1)
    # BUFFER dimension, UNKNOWN format, and ROW_MAJOR layout.
    desc = ResourceDesc(1, 0, len(PAYLOAD), 1, 1, 1, 0, 1, 0, 1, 0)
    return create(stack, device, 27, "CreateCommittedResource", RESOURCE,
                  (PTR, U32, PTR, U32, PTR),
                  (C.byref(properties), 0, C.byref(desc), state, None))


@contextmanager
def mapping(resource, read, written):
    address = PTR()
    call(resource, 8, "Map", (U32, PTR, C.POINTER(PTR)),
         0, C.byref(read), C.byref(address))
    try:
        yield address
    finally:
        method(resource, 9, None, U32, PTR)(resource, 0, C.byref(written))


def open_device(stack):
    native = C.WinDLL("d3d12", winmode=0x800)
    factory = native.D3D12CreateDevice
    factory.argtypes = (PTR, U32, PTR, C.POINTER(PTR))
    factory.restype = HR
    device = PTR()
    check(factory(None, FEATURE_LEVEL_11_0, C.byref(guid(DEVICE)), C.byref(device)),
          "D3D12CreateDevice")
    return adopt(stack, device)


def prepare_copy(stack):
    # Slots are from the Windows SDK d3d12.h interface vtables.
    device = open_device(stack)
    desc = QueueDesc(COPY, 0, 0, 0)
    queue = create(stack, device, 8, "CreateCommandQueue", QUEUE, (PTR,), (C.byref(desc),))
    allocator = create(stack, device, 9, "CreateCommandAllocator", ALLOCATOR, (U32,), (COPY,))
    commands = create(stack, device, 12, "CreateCommandList", COMMAND_LIST,
                      (U32, U32, PTR, PTR), (0, COPY, allocator, None))
    upload = buffer(stack, device, HEAP_UPLOAD, GENERIC_READ)
    readback = buffer(stack, device, HEAP_READBACK, COPY_DEST)
    with mapping(upload, Range(), Range(0, len(PAYLOAD))) as target:
        C.memmove(target, PAYLOAD, len(PAYLOAD))
    method(commands, 15, None, PTR, U64, PTR, U64, U64)(
        commands, readback, 0, upload, 0, len(PAYLOAD)
    )
    call(commands, 9, "Close command list", ())
    start = create(stack, device, 36, "CreateFence", FENCE, (U64, U32), (0, 0))
    finish = create(stack, device, 36, "CreateFence", FENCE, (U64, U32), (0, 0))
    return device, queue, commands, start, finish, readback


@contextmanager
def queued_copy(stack, notice):
    device, queue, commands, start, finish, readback = prepare_copy(stack)
    drain = stack.enter_context(event())
    call(finish, 9, "Register copy drain event", (U64, W.HANDLE), 1, drain)
    call(finish, 9, "Register barrier event", (U64, W.HANDLE), 1, notice)
    call(queue, 15, "Queue wait for test start", (PTR, U64), start, 1)
    released = False
    enqueued = False

    def release():
        nonlocal released
        call(start, 10, "Release GPU queue", (U64,), 1)
        released = True

    try:
        method(queue, 10, None, U32, C.POINTER(PTR))(queue, 1, (PTR * 1)(commands))
        call(queue, 14, "Queue completion fence", (PTR, U64), finish, 1)
        enqueued = True
        yield release, drain, device, finish, readback
    finally:
        if not released:
            release()
        if enqueued:
            wait(drain)


def verify_copy(device, fence, readback):
    call(device, 37, "GetDeviceRemovedReason", ())
    if method(fence, 8, U64)(fence) != 1:
        raise RuntimeError("The GPU copy fence did not complete.")
    with mapping(readback, Range(0, len(PAYLOAD)), Range()) as source:
        if C.string_at(source, len(PAYLOAD)) != PAYLOAD:
            raise RuntimeError("GPU readback bytes differ from the upload.")


def exercise(runtime, test_timeout):
    with ExitStack() as stack:
        notice = stack.enter_context(event())
        release, drain, device, fence, readback = stack.enter_context(queued_copy(stack, notice))
        frame, viewer = stack.enter_context(local_path(runtime))
        health, monitor = stack.enter_context(local_path(runtime))
        reply, producer = stack.enter_context(local_path(runtime))

        send(runtime, frame, b"fence:42:queued")
        post_barrier(runtime, frame, release=notice, timeout_ms=750 if test_timeout else 15_000)
        send(runtime, frame, b"check-frame:42")
        expect(viewer, b"fence:42:queued")
        send(runtime, health, b"renderer:active")
        expect(monitor, b"renderer:active")
        expect_empty(viewer)

        if test_timeout:
            expect(viewer, b"check-frame:42")
            if method(fence, 8, U64)(fence) != 0:
                raise RuntimeError("The test GPU queue ran before release.")
            expect_empty(viewer)
            print("PASS timeout released status while the GPU fence was still pending.")
        release()
        wait(drain)
        verify_copy(device, fence, readback)
        if not test_timeout:
            expect(viewer, b"check-frame:42")

        send(runtime, frame, b"frame-ready:42")
        expect(viewer, b"frame-ready:42")
        expect_empty(producer)
        send(runtime, reply, b"slot-released:42")
        expect(producer, b"slot-released:42")
        print("PASS GPU readback, frame notification, and peer slot release verified.")


if __name__ == "__main__":
    print("\nLwMQ GPU copy fence barrier lab\n")
    with Runtime() as runtime:
        exercise(runtime, test_timeout=False)
        exercise(runtime, test_timeout=True)
