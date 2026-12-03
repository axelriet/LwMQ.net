# SPDX-License-Identifier: MIT
"""A persistent native key-value store with deterministic close."""

from __future__ import annotations

import ctypes as C
from dataclasses import dataclass
from enum import IntEnum

from . import raw
from ._core import (
    Key,
    _Owned,
    _OwnedState,
    bounded,
    check,
    input_bytes,
    output_bytes,
    wide,
)


class Compression(IntEnum):
    NONE = 0
    LZ4 = 1
    DEFLATE = 2


@dataclass(frozen=True, slots=True)
class StoreOptions:
    maximum_size: int = 64 * 1024 * 1024
    read_only: bool = False
    sparse_file: bool = False


class Store(_Owned):
    def __init__(self, path, options: StoreOptions | None = None, *, library=None):
        library = library or raw.NativeLibrary()
        options = options or StoreOptions()
        bounded(options.maximum_size, 0xFFFFFFFFFFFFFFFF, "maximum store size", 1)
        pathname = wide(path)
        handle = raw.LMQ_KVSTORE()
        check(
            library.LmqOpenKvStore(
                pathname,
                2 if options.sparse_file else 0,
                options.maximum_size,
                int(options.read_only),
                C.byref(handle),
            )
        )
        self._own(_OwnedState(library, handle, library.LmqCloseKvStore))
        import threading

        self._serial = threading.RLock()

    def insert(self, key: Key, data, compression: Compression = Compression.NONE):
        data, buffer = input_bytes(data)
        if not data:
            raise ValueError("a store value must not be empty")
        value = key.native()
        with self._serial, self._state.operation() as handle:
            return check(
                self._state.library.LmqAddKvStoreEntry(
                    handle,
                    C.byref(value),
                    buffer,
                    len(data),
                    int(Compression(compression)),
                )
            )

    def value_size(self, key: Key) -> int:
        value = key.native()
        size = raw.SIZE_T()
        with self._serial, self._state.operation() as handle:
            check(
                self._state.library.LmqLookupKvStoreEntry(
                    handle, C.byref(value), C.byref(size)
                )
            )
        return size.value

    def get(self, key: Key) -> bytes:
        value = key.native()
        with self._serial:
            size = raw.SIZE_T(self.value_size(key))
            output = output_bytes(size.value)
            capacity = size.value
            with self._state.operation() as handle:
                check(
                    self._state.library.LmqRetrieveKvStoreEntry(
                        handle, C.byref(value), output, C.byref(size)
                    )
                )
            if size.value > capacity:
                raise RuntimeError("native store returned an invalid byte count")
            return output.raw[: size.value]

    def remove(self, key: Key):
        value = key.native()
        with self._serial, self._state.operation() as handle:
            return check(
                self._state.library.LmqDeleteKvStoreEntry(handle, C.byref(value))
            )
