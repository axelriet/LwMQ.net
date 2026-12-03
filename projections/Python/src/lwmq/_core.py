# SPDX-License-Identifier: MIT
"""Shared ownership, checked conversions, and immutable aligned values."""

from __future__ import annotations

import ctypes as C
import math
import os
import sys
import threading
import weakref
from contextlib import contextmanager
from dataclasses import dataclass

from . import raw


class LwMQError(OSError):
    """A native HRESULT, preserved without mapping it to an errno."""

    def __init__(self, hresult: int):
        self.hresult = hresult & 0xFFFFFFFF
        self.signed_hresult = C.c_int32(hresult).value
        super().__init__(f"LwMQ error 0x{self.hresult:08X}")

    @property
    def is_timeout(self) -> bool:
        return self.hresult == 0x80070102


class Status(int):
    """A successful HRESULT; S_FALSE remains distinct from S_OK."""


def check(hresult: int) -> Status:
    if hresult < 0:
        raise LwMQError(hresult)
    return Status(hresult)


OK = Status(0)
FALSE = Status(1)


def bounded(value: int, maximum: int, name: str = "value", minimum: int = 0) -> int:
    if not isinstance(value, int) or not minimum <= value <= maximum:
        raise ValueError(f"{name} must be between {minimum} and {maximum}")
    return value


def timeout_ms(seconds: float | None) -> int:
    if seconds is None:
        return 0xFFFFFFFF
    if not math.isfinite(seconds) or seconds < 0:
        raise ValueError("timeout must be nonnegative and finite, or None")
    return bounded(math.ceil(seconds * 1000), 0xFFFFFFFE, "timeout in milliseconds")


def wide(value: str | os.PathLike):
    value = os.fspath(value)
    if not isinstance(value, str) or "\0" in value:
        raise ValueError("a Unicode string without embedded nulls is required")
    data = value.encode("utf-16-le", errors="surrogatepass") + b"\0\0"
    return (raw.WCHAR * (len(data) // 2)).from_buffer_copy(data)


def input_bytes(value):
    data = value if isinstance(value, bytes) else memoryview(value).tobytes()
    return data, C.create_string_buffer(data, max(1, len(data)))


def output_bytes(size: int):
    bounded(size, sys.maxsize, "buffer size")
    return C.create_string_buffer(max(size, 1))


@dataclass(frozen=True, slots=True)
class Key:
    """A native 16-byte key. Native calls use separately aligned storage."""

    data: bytes

    def __post_init__(self):
        object.__setattr__(
            self,
            "data",
            self.data
            if isinstance(self.data, bytes)
            else memoryview(self.data).tobytes(),
        )
        if len(self.data) != 16:
            raise ValueError("a key contains exactly 16 bytes")

    def native(self, type_=raw.LMQ_KEY):
        value = raw.aligned_value(type_)
        C.memmove(C.addressof(value), self.data, 16)
        return value

    def __bytes__(self):
        return self.data


class _OwnedState:
    def __init__(self, library, handle, release, after=None):
        self.library, self.handle, self.release, self.after = (
            library,
            handle,
            release,
            after,
        )
        self.lock = threading.RLock()
        self.active = 0
        self.closed = False

    @contextmanager
    def operation(self):
        with self.lock:
            if self.closed:
                raise ValueError("the native resource is closed")
            self.active += 1
        try:
            yield self.handle
        finally:
            with self.lock:
                self.active -= 1

    def close(self, report=True):
        with self.lock:
            if self.closed:
                return OK
            if self.active:
                if report:
                    raise RuntimeError(
                        "finish the active native operation before closing this resource"
                    )
                return FALSE
            hr = self.release(C.byref(self.handle))
            if hr < 0:
                if report:
                    check(hr)
                return Status(1)
            self.closed = True
            if self.after is not None:
                self.after()
                self.after = None
            return Status(hr)

    def transferred(self):
        with self.lock:
            self.closed = True
            if self.after is not None:
                self.after()
                self.after = None


class _Owned:
    def _own(self, state):
        self._state = state
        self._finalizer = weakref.finalize(self, state.close, False)

    def close(self):
        status = self._state.close()
        if self._state.closed:
            self._finalizer.detach()
        return status

    def __enter__(self):
        if self._state.closed:
            raise ValueError("the native resource is closed")
        return self

    def __exit__(self, type_, value, traceback):
        self.close()
