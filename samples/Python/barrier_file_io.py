# SPDX-License-Identifier: MIT
"""Coordinate an overlapped Windows file write and two LwMQ channels."""

import ctypes as C
from ctypes import wintypes as W
from pathlib import Path
from tempfile import TemporaryDirectory

from lwmq.messaging import Runtime

from barrier_lab_common import (
    bind, check_win32, event, expect, expect_empty, local_path, owned_handle,
    post_barrier, send, signal, wait,
)


class Overlapped(C.Structure):
    _fields_ = [
        ("Internal", C.c_size_t), ("InternalHigh", C.c_size_t),
        ("Offset", W.DWORD), ("OffsetHigh", W.DWORD), ("hEvent", W.HANDLE),
    ]


create_file = bind(
    "CreateFileW", W.HANDLE, W.LPCWSTR, W.DWORD, W.DWORD, C.c_void_p,
    W.DWORD, W.DWORD, W.HANDLE,
)
write_file = bind(
    "WriteFile", W.BOOL, W.HANDLE, C.c_void_p, W.DWORD, C.c_void_p,
    C.POINTER(Overlapped),
)
get_result = bind(
    "GetOverlappedResultEx", W.BOOL, W.HANDLE, C.POINTER(Overlapped),
    C.POINTER(W.DWORD), W.DWORD, W.BOOL,
)
cancel_io = bind("CancelIoEx", W.BOOL, W.HANDLE, C.POINTER(Overlapped))
flush = bind("FlushFileBuffers", W.BOOL, W.HANDLE)

PAYLOAD = b"recording segment 42"
ERROR_IO_PENDING = 997
ERROR_ACCESS_DENIED = 5
ERROR_NOT_FOUND = 1168


def finish_write(file, operation, size):
    written = W.DWORD()
    if not get_result(file, C.byref(operation), C.byref(written), 5000, False):
        error = C.WinError(C.get_last_error())
        if error.winerror == 258:
            if not cancel_io(file, C.byref(operation)):
                status = C.get_last_error()
                if status != ERROR_NOT_FOUND:
                    error.add_note(f"CancelIoEx failed: {C.WinError(status)}")
            if not get_result(
                file, C.byref(operation), C.byref(written), 0xFFFFFFFF, False
            ):
                error.add_note(f"Write ended with: {C.WinError(C.get_last_error())}")
        raise error
    if written.value != size:
        raise RuntimeError(f"Expected {size} written bytes, got {written.value}.")


def exercise(runtime, path, fail):
    access = 0x80000000 if fail else 0x40000000  # GENERIC_READ or GENERIC_WRITE.
    file = create_file(str(path), access, 0, None, 3, 0x40000000, None)
    if file == C.c_void_p(-1).value:
        raise C.WinError(C.get_last_error())

    with owned_handle(file), event() as done, event() as reached, event() as release:
        with local_path(runtime) as (record, reader), local_path(runtime) as (status, monitor):
            send(runtime, record, b"segment:42")
            post_barrier(runtime, record, reached=reached, release=release)
            wait(reached)
            expect(reader, b"segment:42")

            operation = Overlapped(hEvent=done)
            source = C.create_string_buffer(PAYLOAD)
            started = write_file(file, source, len(PAYLOAD), None, C.byref(operation))
            result = 0 if started else C.get_last_error()
            # Drain an accepted write before releasing its storage, even if a
            # progress check raises. Completion publication remains separate.
            try:
                send(runtime, status, b"recorder:active")
                expect(monitor, b"recorder:active")
                expect_empty(reader)
            except BaseException as error:
                if result in (0, ERROR_IO_PENDING):
                    try:
                        finish_write(file, operation, len(PAYLOAD))
                    except (OSError, RuntimeError) as write_error:
                        error.add_note(f"Write cleanup failed: {write_error}")
                raise
            if result in (0, ERROR_IO_PENDING):
                finish_write(file, operation, len(PAYLOAD))

            if fail:
                if result != ERROR_ACCESS_DENIED:
                    raise RuntimeError(f"Expected access denied, got Win32 {result}.")
                send(runtime, status, b"segment:42:error:5")
                expect(monitor, b"segment:42:error:5")
            else:
                if result not in (0, ERROR_IO_PENDING):
                    raise C.WinError(result)
                check_win32(flush(file))
                send(runtime, record, b"segment:42:complete")
                expect_empty(reader)

            signal(release)
            if fail:
                expect_empty(reader)
            else:
                expect(reader, b"segment:42:complete")

    if path.read_bytes() != (b"" if fail else PAYLOAD):
        raise RuntimeError("The file bytes differ from the expected result.")


if __name__ == "__main__":
    print("\nLwMQ overlapped file I/O barrier lab\n")
    with Runtime() as runtime, TemporaryDirectory(prefix="lwmq-barrier-io-") as directory:
        segment = Path(directory) / "segment.bin"
        segment.write_bytes(b"")
        exercise(runtime, segment, fail=False)
        print("PASS progress continued and the completion record followed a verified write.")
        segment.write_bytes(b"")
        exercise(runtime, segment, fail=True)
        print("PASS access denied reached the control path without a completion record.")
