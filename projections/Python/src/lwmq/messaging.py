# SPDX-License-Identifier: MIT
"""Blocking message and raw-buffer channels with deterministic ownership.

Use finite timeouts to coordinate shutdown. Close rejects an active operation
or outstanding raw buffer. Received messages contain owned Python bytes.
"""

from __future__ import annotations

import ctypes as C
import operator
import struct
import sys
import threading
import weakref
from collections.abc import Callable
from contextlib import contextmanager
from dataclasses import dataclass
from enum import IntEnum, IntFlag

from . import raw
from ._core import FALSE, OK, Status, bounded, check, input_bytes, timeout_ms, wide

_RUNTIME_LOCK = threading.RLock()


class ChannelType(IntEnum):
    ONE_TO_ONE = 1
    ONE_TO_MANY = 2
    MANY_TO_ONE = 3
    MANY_TO_MANY = 4
    RAW_ONE_TO_ONE = 0x8001
    RAW_ONE_TO_MANY = 0x8002
    RAW_MANY_TO_ONE = 0x8003
    RAW_MANY_TO_MANY = 0x8004
    IPC_DIRECT_ONE_TO_ONE = raw.LMQ_CHANNELTYPE_IPC_DIRECT_ONE_TO_ONE


class Role(IntEnum):
    CLIENT = 1
    SERVER = 2


class Direction(IntFlag):
    SEND = 1
    RECEIVE = 2
    DUPLEX = 3


class Timestamp(IntEnum):
    NONE = 0
    SYSTEM_TIME = 0xFFFFFFFFFFFFFFFF
    PRECISE_SYSTEM_TIME = 0xFFFFFFFFFFFFFFFE


@dataclass(frozen=True, slots=True)
class TransportOptions:
    buffer_size: int = 65536
    send_buffers: int = 16
    receive_buffers: int = 16
    direction: Direction = Direction.DUPLEX
    role: Role | None = None

    @classmethod
    def in_process(cls, direction: Direction = Direction.DUPLEX):
        return cls(0, 0, 0, direction)


class _RuntimeState:
    def __init__(self, library):
        self.library = library
        self.lock = threading.RLock()
        self.references = 1
        with _RUNTIME_LOCK:
            check(library.LmqInitialize(raw.LMQ_CURRENT_API_VERSION))

    def pin(self):
        with self.lock:
            if self.references == 0:
                raise ValueError("the native runtime is terminated")
            self.references += 1

    def release(self):
        with self.lock:
            self.references -= 1
            if self.references == 0:
                with _RUNTIME_LOCK:
                    check(self.library.LmqTerminate())


class Runtime:
    """Initialization retained by channels and outgoing messages until cleanup."""

    def __init__(self, library=None):
        self.library = library or raw.NativeLibrary()
        self._state = _RuntimeState(self.library)
        self._lock = threading.RLock()
        self._closed = False
        self._finalizer = weakref.finalize(self, self._state.release)

    def _pin(self):
        with self._lock:
            if self._closed:
                raise ValueError("the runtime owner is closed")
            self._state.pin()
            return self._state

    def close(self):
        with self._lock:
            if not self._closed:
                self._closed = True
                self._finalizer()

    def __enter__(self):
        return self

    def __exit__(self, *args):
        self.close()


class _ChannelState:
    def __init__(self, runtime, kind):
        self.runtime = runtime._pin()
        self.library = self.runtime.library
        self.handle = raw.LMQ_CHANNEL()
        self.lock = threading.RLock()
        self.receive_lock = threading.Lock()
        self.direct_visitor_thread = None
        self.active = self.buffers = 0
        self.opened = self.closed = False
        try:
            self.kind = ChannelType(kind)
            check(self.library.LmqCreateChannel(int(self.kind), C.byref(self.handle)))
        except BaseException:
            self.runtime.release()
            raise

    def reject_direct_visitor_reentry(self):
        thread = self.direct_visitor_thread
        if thread is not None and thread == threading.get_ident():
            raise RuntimeError("keep channel operations outside its IPC Direct visitor")

    @contextmanager
    def operation(self):
        self.reject_direct_visitor_reentry()
        with self.lock:
            if self.closed or not self.opened:
                raise ValueError("open the channel before this operation")
            self.active += 1
        try:
            yield self.handle
        finally:
            with self.lock:
                self.active -= 1

    def close(self, linger_ms=0, report=True):
        with self.lock:
            if self.closed:
                return OK
            if self.active or self.buffers:
                if report:
                    raise RuntimeError(
                        "finish active operations and return every raw buffer before closing the channel"
                    )
                return FALSE
            if self.opened:
                hr = self.library.LmqCloseChannel(self.handle, linger_ms)
                if hr < 0:
                    if report:
                        check(hr)
                    return FALSE
                self.opened = False
            hr = self.library.LmqDestroyChannel(C.byref(self.handle))
            if hr < 0:
                if report:
                    check(hr)
                return FALSE
            self.closed = True
            self.runtime.release()
            return Status(hr)


class Channel:
    """Native channel. Child senders/transports retain it; close is checked."""

    def __init__(self, runtime: Runtime, kind: ChannelType = ChannelType.ONE_TO_ONE):
        self._state = _ChannelState(runtime, kind)
        self._finalizer = weakref.finalize(self, self._state.close, 0, False)

    def add_transport(self, descriptor: str, options: TransportOptions | None = None):
        return self._add_transport(descriptor, options or TransportOptions(), 0)

    def add_ipc_direct_transport(
        self, descriptor: str, max_payload: int, direction: Direction = Direction.DUPLEX
    ):
        """Add the IPC Direct transport for a trusted peer."""
        if self._state.kind != ChannelType.IPC_DIRECT_ONE_TO_ONE:
            raise ValueError("create an IPC Direct channel first")
        return self._add_transport(
            descriptor,
            TransportOptions(max_payload, 0, 0, direction),
            raw.LMQ_TRANSPORTCREATIONFLAGS_TRUSTED_PEER,
        )

    def _add_transport(self, descriptor, options, flags):
        bounded(options.buffer_size, sys.maxsize, "buffer size")
        bounded(options.send_buffers, 0x7FFFFFFF, "send buffer count")
        bounded(options.receive_buffers, 0x7FFFFFFF, "receive buffer count")
        if int(options.direction) not in (1, 2, 3):
            raise ValueError("direction must be SEND, RECEIVE, or DUPLEX")
        direction = Direction(options.direction)
        role = None if options.role is None else Role(options.role)
        name = wide(descriptor)
        handle = raw.LMQ_TRANSPORT()
        with self._state.lock:
            if self._state.closed or self._state.opened:
                raise ValueError("add transports before opening the channel")
            check(
                self._state.library.LmqAddTransport(
                    self._state.handle,
                    name,
                    options.buffer_size,
                    options.send_buffers if direction & Direction.SEND else 0,
                    options.receive_buffers if direction & Direction.RECEIVE else 0,
                    int(direction) | flags,
                    C.byref(handle),
                )
            )
            if role is not None:
                check(self._state.library.LmqSetTransportRole(handle, int(role)))
        return Transport(self, handle, direction)

    def add_sender(
        self, *, capacity=0, tagged=False, discard: str | None = None, priority=3
    ):
        bounded(capacity, 0x7FFFFFFF, "queue capacity")
        bounded(priority, 6, "queue priority")
        if discard not in (None, "oldest", "newest") or (discard and capacity == 0):
            raise ValueError(
                "discard needs a positive capacity and 'oldest' or 'newest'"
            )
        kind = (
            (6 if tagged else 4)
            if discard == "oldest"
            else ((7 if tagged else 5) if discard else (3 if tagged else 2))
        )
        handle = raw.LMQ_SENDQUEUE()
        with self._state.lock:
            if self._state.closed or self._state.opened:
                raise ValueError("add send queues before opening the channel")
            check(
                self._state.library.LmqAddSendQueue(
                    self._state.handle, kind, priority, capacity, C.byref(handle)
                )
            )
        return Sender(self, handle, bool(capacity and discard is None), tagged)

    def add_ipc_direct_sender(self):
        """Add one IPC Direct queue for one producing thread."""
        if self._state.kind != ChannelType.IPC_DIRECT_ONE_TO_ONE:
            raise ValueError("create an IPC Direct channel first")
        handle = raw.LMQ_SENDQUEUE()
        with self._state.lock:
            if self._state.closed or self._state.opened:
                raise ValueError("add send queues before opening the channel")
            check(
                self._state.library.LmqAddSendQueue(
                    self._state.handle,
                    raw.LMQ_SENDQUEUETYPE_IPC_DIRECT,
                    raw.LMQ_SENDQUEUEPRIORITY_NORMAL,
                    raw.LMQ_QUEUECAPACITY_NA,
                    C.byref(handle),
                )
            )
        return IpcDirectSender(self, handle)

    def open(self, role: Role, *, receive=True, capacity=0, discard: str | None = None):
        self._state.reject_direct_visitor_reentry()
        bounded(capacity, 0x7FFFFFFF, "receive capacity")
        if discard not in (None, "oldest", "newest") or (
            discard and (capacity == 0 or not receive)
        ):
            raise ValueError("receive discard policy needs a positive capacity")
        if capacity and not discard:
            raise ValueError("bounded receive queues need a discard policy")
        kind = (
            0
            if not receive
            else (3 if discard == "oldest" else (4 if discard == "newest" else 1))
        )
        with self._state.lock:
            if self._state.closed:
                raise ValueError("the channel is closed")
            status = check(
                self._state.library.LmqOpenChannel(
                    self._state.handle, int(Role(role)), kind, capacity
                )
            )
            self._state.opened = True
            return status

    def flush(self, timeout: float | None = 5.0):
        with self._state.operation() as handle:
            return check(
                self._state.library.LmqFlushChannel(handle, timeout_ms(timeout))
            )

    def receive(self, timeout: float | None = 5.0):
        self._state.reject_direct_visitor_reentry()
        with self._state.receive_lock, self._state.operation() as handle:
            message = raw.LMQ_MESSAGE()
            check(
                self._state.library.LmqReceiveMessage(
                    handle, timeout_ms(timeout), None, None, C.byref(message)
                )
            )
            try:
                frames = _frames(self._state.library, message)
            finally:
                check(self._state.library.LmqDisposeReceivedMessage(C.byref(message)))
        return ReceivedMessage(frames)

    def read_ipc_direct(self, timeout: float | None = 5.0) -> Frame:
        """Read one IPC Direct frame into Python-owned bytes."""
        frame = None

        def copy_frame(payload, timestamp):
            nonlocal frame
            frame = Frame(bytes(payload), timestamp)

        self.visit_ipc_direct(copy_frame, timeout)
        assert frame is not None
        return frame

    def visit_ipc_direct(
        self,
        visitor: Callable[[BorrowedIpcDirectPayload, int], None],
        timeout: float | None = 5.0,
    ) -> None:
        """Visit a read-only IPC Direct payload on the receiving thread."""
        state = self._state
        if state.kind != ChannelType.IPC_DIRECT_ONE_TO_ONE:
            raise ValueError("read from an IPC Direct channel")
        if not callable(visitor):
            raise TypeError("visitor must be callable")
        state.reject_direct_visitor_reentry()
        error = None
        visited = False

        @raw.PLMQ_IPCDIRECTMESSAGECALLBACK
        def visit(data, size, timestamp, _):
            nonlocal error, visited
            try:
                if size > sys.maxsize or (size and not data):
                    raise RuntimeError("native IPC Direct frame has an invalid extent")
                payload = BorrowedIpcDirectPayload._borrow(data or 0, size)
                state.direct_visitor_thread = threading.get_ident()
                try:
                    visitor(payload, timestamp)
                    visited = True
                finally:
                    payload._invalidate()
                    state.direct_visitor_thread = None
            except BaseException as failure:
                error = failure

        with state.receive_lock, state.operation() as handle:
            check(
                state.library.LmqReadIpcDirectMessage(
                    handle, visit, None, timeout_ms(timeout)
                )
            )
        if error is not None:
            raise error
        if not visited:
            raise RuntimeError("IPC Direct did not return a frame")

    def _read_control(self, code, type_):
        output = type_()
        with self._state.operation() as handle:
            check(
                self._state.library.LmqChannelControl(
                    handle, code, None, 0, C.byref(output), C.sizeof(output), None
                )
            )
        return output

    def statistics(self):
        return self._read_control(
            raw.LMQ_CHANNELCONTROLCODE_GETSTATISTICS, raw.LMQ_CHANNELSTATISTICS
        )

    def failure_status(self):
        return self._read_control(
            raw.LMQ_CHANNELCONTROLCODE_GETFAILURESTATUS, raw.LMQ_CHANNELFAILURESTATUS
        )

    def close(self, linger: float | None = 0.0):
        self._state.reject_direct_visitor_reentry()
        status = self._state.close(timeout_ms(linger))
        if self._state.closed:
            self._finalizer.detach()
        return status

    def __enter__(self):
        return self

    def __exit__(self, *args):
        self.close()


class BorrowedIpcDirectPayload:
    """Read-only payload access valid on the receiving thread during the visitor."""

    __slots__ = ("__address", "__length", "__thread")

    def __init__(self):
        raise TypeError("IPC Direct supplies this payload to the visitor")

    @classmethod
    def _borrow(cls, address: int, length: int) -> BorrowedIpcDirectPayload:
        payload = object.__new__(cls)
        payload.__address = address
        payload.__length = length
        payload.__thread = threading.get_ident()
        return payload

    def _invalidate(self):
        self.__address = None

    def __checked_address(self) -> int:
        address = self.__address
        if address is None or self.__thread != threading.get_ident():
            raise RuntimeError("IPC Direct payload is valid only inside the receiving visitor")
        return address

    def __reduce_ex__(self, protocol):
        raise TypeError("a borrowed IPC Direct payload cannot be copied or serialized")

    def __getstate__(self):
        raise TypeError("a borrowed IPC Direct payload cannot be serialized")

    def __len__(self) -> int:
        self.__checked_address()
        return self.__length

    def __getitem__(self, index: int) -> int:
        index = operator.index(index)
        address = self.__checked_address()
        if index < 0:
            index += self.__length
        if not 0 <= index < self.__length:
            raise IndexError("IPC Direct payload index out of range")
        return C.c_ubyte.from_address(address + index).value

    def unpack_from(self, format: str, offset: int = 0) -> tuple:
        """Decode structured fields directly from the payload."""
        offset = operator.index(offset)
        address = self.__checked_address()
        buffer_type = C.c_ubyte * self.__length
        data = buffer_type.from_address(address) if self.__length else buffer_type()
        return struct.unpack_from(format, data, offset)

    def __bytes__(self) -> bytes:
        """Copy the payload into independently owned bytes."""
        address = self.__checked_address()
        return C.string_at(address, self.__length) if self.__length else b""


@dataclass(frozen=True, slots=True)
class Frame:
    data: bytes
    timestamp: int = 0


@dataclass(frozen=True, slots=True)
class ReceivedMessage:
    """Frames copied into Python-owned bytes; no native receive allocation escapes."""

    frames: tuple[Frame, ...]

    def to_message(self, runtime: Runtime):
        result = Message(runtime)
        try:
            for frame in self.frames:
                result.append(frame.data, frame.timestamp)
            return result
        except BaseException:
            result.close()
            raise


def _frames(library, handle):
    count = raw.USHORT()
    check(library.LmqGetFrameCount(handle, C.byref(count), None))
    result = []
    for index in range(count.value):
        data, size, timestamp = raw.PCVOID(), raw.UINT64(), raw.ULONG64()
        check(
            library.LmqGetFrameData(
                handle, index, C.byref(data), C.byref(size), C.byref(timestamp), None
            )
        )
        if size.value > sys.maxsize or (size.value and not data):
            raise RuntimeError("native message returned an invalid frame extent")
        result.append(
            Frame(C.string_at(data, size.value) if size.value else b"", timestamp.value)
        )
    return tuple(result)


class Message:
    """An outgoing message with copied frames. Success transfers native ownership."""

    def __init__(self, runtime: Runtime):
        from ._core import _OwnedState

        state = runtime._pin()
        handle = raw.LMQ_MESSAGE()
        try:
            check(state.library.LmqCreateMessage(1, C.byref(handle)))
        except BaseException:
            state.release()
            raise
        self._state = _OwnedState(
            state.library,
            handle,
            state.library.LmqDestroyUnpostedMessage,
            state.release,
        )
        self._finalizer = weakref.finalize(self, self._state.close, False)

    @classmethod
    def _adopt(cls, state, handle):
        """Takes over a native message and the pinned runtime state."""
        from ._core import _OwnedState

        self = cls.__new__(cls)
        self._state = _OwnedState(
            state.library,
            handle,
            state.library.LmqDestroyUnpostedMessage,
            state.release,
        )
        self._finalizer = weakref.finalize(self, self._state.close, False)
        return self

    def append(self, data, timestamp: int = Timestamp.NONE):
        bounded(timestamp, 0xFFFFFFFFFFFFFFFF, "timestamp")
        data, buffer = input_bytes(data)
        with self._state.lock, self._state.operation() as handle:
            return check(
                self._state.library.LmqAppendFrame(handle, buffer, len(data), timestamp)
            )

    @property
    def frames(self):
        with self._state.lock, self._state.operation() as handle:
            return _frames(self._state.library, handle)

    def close(self):
        status = self._state.close()
        if self._state.closed:
            self._finalizer.detach()
        return status

    def __enter__(self):
        return self

    def __exit__(self, *args):
        self.close()


class Sender:
    """Multiproducer send queue. A failed post keeps the message owned by Python."""

    def __init__(self, channel, handle, blocking, tagged):
        self.channel, self.handle, self.blocking, self.tagged = (
            channel,
            handle,
            blocking,
            tagged,
        )

    def post(
        self, message: Message, timeout: float | None = 0.0, *, tag: int | None = None
    ):
        milliseconds = timeout_ms(timeout)
        if milliseconds and not self.blocking:
            raise ValueError("nonblocking queues require timeout=0")
        if tag is not None and not self.tagged:
            raise ValueError("a tag requires a tagged send queue")
        if tag is not None:
            bounded(tag, 0x7FFFFFFFFFFFFFFF, "tag", -0x8000000000000000)
        with (
            self.channel._state.operation(),
            message._state.lock,
            message._state.operation(),
        ):
            if tag is None:
                status = check(
                    self.channel._state.library.LmqPostMessage(
                        self.handle, C.byref(message._state.handle), milliseconds
                    )
                )
            else:
                status = check(
                    self.channel._state.library.LmqPostMessageWithTag(
                        self.handle, C.byref(message._state.handle), tag, milliseconds
                    )
                )
            message._state.transferred()
            message._finalizer.detach()
            return status


class IpcDirectSender:
    """One IPC Direct queue for one producing thread."""

    def __init__(self, channel, handle):
        self._channel = channel
        self._handle = handle
        self._write_lock = threading.Lock()

    def write(
        self, data, timeout: float | None = 5.0, *, timestamp: int = Timestamp.NONE
    ) -> Status:
        """Copy and publish one message. Zero polls and None waits indefinitely."""
        timestamp = bounded(timestamp, 0xFFFFFFFFFFFFFFFF, "timestamp")
        payload = data if isinstance(data, bytes) else memoryview(data).tobytes()
        if not self._write_lock.acquire(blocking=False):
            raise RuntimeError(
                "use a separate IPC Direct queue for each producing thread"
            )
        try:
            with self._channel._state.operation():
                return check(
                    self._channel._state.library.LmqWriteIpcDirectMessage(
                        self._handle,
                        payload,
                        len(payload),
                        timestamp,
                        timeout_ms(timeout),
                    )
                )
        finally:
            self._write_lock.release()


def buffer_limits(descriptor: str, *, library=None):
    output = raw.LMQ_TRANSPORTBUFFERLIMITS()
    check(
        (library or raw.NativeLibrary()).LmqQueryTransportBufferLimits(
            wide(descriptor), C.byref(output), C.sizeof(output)
        )
    )
    return output


class BufferDiscardedError(RuntimeError):
    """Native disposal reported S_FALSE; bytes from a lost connection are rejected."""

    status = FALSE


class Transport:
    """Unique raw-buffer access token. It keeps its channel owner alive."""

    def __init__(self, channel, handle, direction):
        self.channel, self.handle, self.direction = channel, handle, direction
        self._locks = [threading.RLock(), threading.RLock()]
        self._outstanding = [False, False]

    def _get(self, receive, timeout):
        if self.channel._state.kind not in (
            ChannelType.RAW_ONE_TO_ONE,
            ChannelType.RAW_MANY_TO_ONE,
        ):
            raise ValueError("direct buffers need an application raw channel")
        if not self.direction & (Direction.RECEIVE if receive else Direction.SEND):
            raise ValueError("the transport does not support this direction")
        with self._locks[int(receive)]:
            if self._outstanding[int(receive)]:
                raise RuntimeError("return the previous buffer in this direction first")
            with self.channel._state.operation():
                buffer = raw.PLMQ_TRANSPORTBUFFER()
                function = (
                    self.channel._state.library.LmqRawChannelReceiveBuffer
                    if receive
                    else self.channel._state.library.LmqRawChannelGetBuffer
                )
                check(function(self.handle, timeout_ms(timeout), C.byref(buffer)))
                if not buffer:
                    raise RuntimeError("native transport returned no buffer")
                size = buffer.contents.BufferSizeBytes
                if size > sys.maxsize or (size and not buffer.contents.Buffer):
                    check(
                        self.channel._state.library.LmqRawChannelDisposeBuffer(
                            self.handle, C.byref(buffer), 0
                        )
                    )
                    raise RuntimeError(
                        "native transport returned an invalid buffer extent"
                    )
                with self.channel._state.lock:
                    self.channel._state.buffers += 1
                self._outstanding[int(receive)] = True
                return RawBuffer(_BufferState(self, buffer, receive, size))

    def get_buffer(self, timeout: float | None = 5.0):
        return self._get(False, timeout)

    def receive_buffer(self, timeout: float | None = 5.0):
        return self._get(True, timeout)


class _BufferState:
    def __init__(self, transport, buffer, receive, capacity):
        self.transport, self.buffer, self.receive, self.capacity = (
            transport,
            buffer,
            receive,
            capacity,
        )
        self.lock = threading.RLock()
        self.closed = False
        self.written = 0

    def finish(self):
        self.closed = True
        with (
            self.transport._locks[int(self.receive)],
            self.transport.channel._state.lock,
        ):
            self.transport._outstanding[int(self.receive)] = False
            self.transport.channel._state.buffers -= 1

    def dispose(self, report=True, erase=False):
        with self.lock:
            if self.closed:
                return OK
            if not self.receive:
                self.buffer.contents.BufferSizeBytes = self.capacity
            hr = self.transport.channel._state.library.LmqRawChannelDisposeBuffer(
                self.transport.handle, C.byref(self.buffer), int(erase)
            )
            if hr < 0:
                if report:
                    check(hr)
                return FALSE
            self.finish()
            return Status(hr)


class RawBuffer:
    """Owned native buffer guard with copy methods, not an escaping memoryview."""

    def __init__(self, state):
        self._state = state
        self._finalizer = weakref.finalize(self, state.dispose, False)

    @property
    def capacity(self):
        return self._state.capacity

    def write(self, data):
        state = self._state
        data, buffer = input_bytes(data)
        with state.lock:
            if state.closed or state.receive:
                raise ValueError("write needs an open send buffer")
            if len(data) > state.capacity:
                raise ValueError("input exceeds the transport buffer capacity")
            C.memmove(state.buffer.contents.Buffer, buffer, len(data))
            state.written = len(data)
        return len(data)

    def send(self, size: int | None = None, *, erase=False):
        state = self._state
        with state.lock:
            if state.closed or state.receive:
                raise ValueError("send needs an open send buffer")
            size = (
                state.written
                if size is None
                else bounded(size, state.written, "initialized byte count")
            )
            state.buffer.contents.BufferSizeBytes = size
            check(
                state.transport.channel._state.library.LmqRawChannelSendBuffer(
                    state.transport.handle, C.byref(state.buffer), int(erase)
                )
            )
            state.finish()
            self._finalizer.detach()
            return OK

    def read(self) -> bytes:
        """Copy, dispose, and accept bytes only when disposal reports S_OK."""
        state = self._state
        with state.lock:
            if state.closed or not state.receive:
                raise ValueError("read needs an open receive buffer")
            data = (
                C.string_at(state.buffer.contents.Buffer, state.capacity)
                if state.capacity
                else b""
            )
            status = self.close()
            if status != OK:
                raise BufferDiscardedError(
                    "discard the buffer: native disposal reported S_FALSE"
                )
            return data

    def close(self, *, erase=False):
        status = self._state.dispose(erase=erase)
        if self._state.closed:
            self._finalizer.detach()
        return status

    def __enter__(self):
        return self

    def __exit__(self, *args):
        self.close()
