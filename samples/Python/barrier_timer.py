# SPDX-License-Identifier: MIT
"""Release queued messages with one-shot and periodic Windows timers."""

import ctypes as C
from ctypes import wintypes as W
from uuid import uuid4

from lwmq import LwMQError, raw
from lwmq.messaging import Channel, Direction, Message, Role, Runtime, TransportOptions

kernel = C.WinDLL("kernel32", use_last_error=True)
kernel.CreateWaitableTimerW.argtypes = (C.c_void_p, W.BOOL, W.LPCWSTR)
kernel.CreateWaitableTimerW.restype = W.HANDLE
kernel.SetWaitableTimer.argtypes = (
    W.HANDLE, C.POINTER(C.c_longlong), W.LONG, C.c_void_p, C.c_void_p, W.BOOL
)
kernel.SetWaitableTimer.restype = W.BOOL
kernel.CloseHandle.argtypes = (W.HANDLE,)
kernel.CloseHandle.restype = W.BOOL


def post_wait(library, queue, timer):
    barrier = raw.LMQ_MESSAGEBARRIER()
    status = library.LmqCreateMessageBarrier(
        raw.LMQ_MESSAGEBARRIER_WAITBARRIER, None, timer, 15_000, C.byref(barrier)
    )
    if status < 0:
        raise LwMQError(status)
    status = library.LmqPostMessageBarrier(queue.handle, C.byref(barrier), 0)
    if status < 0:
        error = LwMQError(status)
        cleanup = library.LmqDestroyUnpostedMessageBarrier(C.byref(barrier))
        if cleanup < 0:
            error.add_note(f"Barrier cleanup failed: {LwMQError(cleanup)}")
        raise error


def post_message(runtime, queue, payload):
    with Message(runtime) as message:
        message.append(payload)
        queue.post(message)


def receive_message(receiver, expected):
    frames = receiver.receive(5).frames
    if len(frames) != 1 or frames[0].data != expected:
        raise RuntimeError(f"Expected one frame with {expected!r}")


def run_exchange(runtime, timer, period_ms, batches):
    uri = f"inproc://barrier-timer-{uuid4()}"
    with Channel(runtime) as receiver, Channel(runtime) as sender:
        receiver.add_transport(uri, TransportOptions.in_process(Direction.RECEIVE))
        sender.add_transport(uri, TransportOptions.in_process(Direction.SEND))
        queue = sender.add_sender()
        receiver.open(Role.SERVER)
        sender.open(Role.CLIENT, receive=False)

        post_message(runtime, queue, b"ready")
        for batch in batches:
            post_wait(runtime.library, queue, timer)
            for payload in batch:
                post_message(runtime, queue, payload)

        receive_message(receiver, b"ready")
        try:
            receiver.receive(0.1)
        except LwMQError as error:
            if not error.is_timeout:
                raise
        else:
            raise RuntimeError("A batch arrived before the timer was armed.")

        due_time = C.c_longlong(-2_500_000)  # Relative due time of 250 ms.
        if not kernel.SetWaitableTimer(
            timer, C.byref(due_time), period_ms, None, None, False
        ):
            raise C.WinError(C.get_last_error())

        for batch in batches:
            for payload in batch:
                receive_message(receiver, payload)


def run_case(runtime, period_ms, batches):
    timer = kernel.CreateWaitableTimerW(None, False, None)
    if not timer:
        raise C.WinError(C.get_last_error())
    try:
        run_exchange(runtime, timer, period_ms, batches)
    except BaseException as error:
        if not kernel.CloseHandle(timer):
            error.add_note(f"Timer close failed: {C.WinError(C.get_last_error())}")
        raise
    else:
        if not kernel.CloseHandle(timer):
            raise C.WinError(C.get_last_error())


if __name__ == "__main__":
    print("\nLwMQ waitable timer barriers\n")
    with Runtime() as runtime:
        run_case(runtime, 0, ((b"one", b"two"),))
        print("One-shot timer: two messages verified after release.")
        run_case(runtime, 250, ((b"one", b"two"), (b"three", b"four")))
        print("Periodic timer: two batches verified in order.")
