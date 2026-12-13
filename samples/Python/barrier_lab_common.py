# SPDX-License-Identifier: MIT
"""Shared Windows events, channels, and barrier operations for the labs."""

import ctypes as C
from contextlib import contextmanager
from ctypes import wintypes as W
from uuid import uuid4

from lwmq import LwMQError, raw
from lwmq.messaging import Channel, Direction, Message, Role, TransportOptions

kernel = C.WinDLL("kernel32", use_last_error=True, winmode=0x800)


def bind(name, result, *arguments):
    function = getattr(kernel, name)
    function.restype = result
    function.argtypes = arguments
    return function


create_event = bind("CreateEventW", W.HANDLE, C.c_void_p, W.BOOL, W.BOOL, W.LPCWSTR)
set_event = bind("SetEvent", W.BOOL, W.HANDLE)
close_handle = bind("CloseHandle", W.BOOL, W.HANDLE)
wait_single = bind("WaitForSingleObject", W.DWORD, W.HANDLE, W.DWORD)


def check_win32(success):
    if not success:
        raise C.WinError(C.get_last_error())


def check_hresult(status):
    if status < 0:
        raise LwMQError(status)


@contextmanager
def owned_handle(handle):
    try:
        yield handle
    except BaseException as error:
        if not close_handle(handle):
            error.add_note(f"CloseHandle failed: {C.WinError(C.get_last_error())}")
        raise
    else:
        check_win32(close_handle(handle))


@contextmanager
def event():
    handle = create_event(None, True, False, None)
    check_win32(handle)
    with owned_handle(handle):
        yield handle


def signal(handle):
    check_win32(set_event(handle))


def wait(handle, milliseconds=5000):
    status = wait_single(handle, milliseconds)
    if status == 0x102:
        raise TimeoutError("The event did not signal before its deadline.")
    if status != 0:
        raise C.WinError(C.get_last_error())


def post_barrier(runtime, sender, *, reached=None, release=None, timeout_ms=15_000):
    if release is None:
        kind = raw.LMQ_MESSAGEBARRIER_SIGNALBARRIER
        timeout_ms = 0
    elif reached is None:
        kind = raw.LMQ_MESSAGEBARRIER_WAITBARRIER
    else:
        kind = raw.LMQ_MESSAGEBARRIER_SIGNALANDWAITBARRIER
    native = runtime.library
    barrier = raw.LMQ_MESSAGEBARRIER()
    check_hresult(native.LmqCreateMessageBarrier(
        kind, reached, release, timeout_ms, C.byref(barrier)
    ))
    status = native.LmqPostMessageBarrier(sender.handle, C.byref(barrier), 0)
    if status < 0:
        error = LwMQError(status)
        cleanup = native.LmqDestroyUnpostedMessageBarrier(C.byref(barrier))
        if cleanup < 0:
            error.add_note(f"Barrier cleanup failed: {LwMQError(cleanup)}")
        raise error


@contextmanager
def local_path(runtime):
    uri = f"inproc://barrier-lab-{uuid4()}"
    with Channel(runtime) as receiver, Channel(runtime) as sender:
        receiver.add_transport(uri, TransportOptions.in_process(Direction.RECEIVE))
        sender.add_transport(uri, TransportOptions.in_process(Direction.SEND))
        queue = sender.add_sender()
        receiver.open(Role.SERVER)
        sender.open(Role.CLIENT, receive=False)
        yield queue, receiver


def send(runtime, queue, payload):
    with Message(runtime) as message:
        message.append(payload)
        queue.post(message)


def receive(channel, timeout=5):
    frames = channel.receive(timeout).frames
    if len(frames) != 1:
        raise RuntimeError("Expected exactly one message frame.")
    return frames[0].data


def expect(channel, expected):
    actual = receive(channel)
    if actual != expected:
        raise RuntimeError(f"Expected {expected!r}, received {actual!r}.")


def expect_empty(channel):
    try:
        actual = receive(channel, 0.15)
    except LwMQError as error:
        if not error.is_timeout:
            raise
    else:
        raise RuntimeError(f"Unexpected message while the channel waited: {actual!r}.")
