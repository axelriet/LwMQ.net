# SPDX-License-Identifier: MIT
"""Allocator-paired compression workspaces and native-created blobs."""

from __future__ import annotations

import ctypes as C
import threading
from enum import IntEnum

from . import raw
from ._core import _Owned, _OwnedState, check, input_bytes, output_bytes


class Compression(IntEnum):
    LZ4 = 1
    DEFLATE = 2


def _input(data):
    data, buffer = input_bytes(data)
    if not 1 <= len(data) <= raw.LMQ_MAX_UNCOMPRESSED_DATA_SIZE:
        raise ValueError("input is outside the native compression size limits")
    return data, buffer


class Workspace(_Owned):
    def __init__(self, algorithm: Compression, *, library=None):
        library = library or raw.NativeLibrary()
        self.algorithm = Compression(algorithm)
        handle = raw.LMQ_COMPRESSIONWORKSPACE()
        check(
            library.LmqAllocateCompressionWorkspace(
                int(self.algorithm), C.byref(handle)
            )
        )
        self._serial = threading.RLock()
        self._own(_OwnedState(library, handle, library.LmqFreeCompressionWorkspace))

    def compress(self, data, *, capacity: int) -> bytes:
        data, buffer = _input(data)
        output = output_bytes(capacity)
        size = raw.SIZE_T()
        with self._serial, self._state.operation() as handle:
            check(
                self._state.library.LmqCompressBuffer(
                    buffer,
                    len(data),
                    output,
                    capacity,
                    int(self.algorithm),
                    C.byref(size),
                    handle,
                )
            )
        if size.value > capacity:
            raise RuntimeError("native compression returned an invalid byte count")
        return output.raw[: size.value]


def decompress(data, algorithm: Compression, *, capacity: int, library=None) -> bytes:
    library = library or raw.NativeLibrary()
    data, buffer = input_bytes(data)
    if not data or not 1 <= capacity <= raw.LMQ_MAX_UNCOMPRESSED_DATA_SIZE:
        raise ValueError("compressed input and bounded output must be nonempty")
    output = output_bytes(capacity)
    size = raw.SIZE_T()
    check(
        library.LmqDecompressBuffer(
            buffer,
            len(data),
            output,
            capacity,
            int(Compression(algorithm)),
            C.byref(size),
        )
    )
    if size.value > capacity:
        raise RuntimeError("native decompression returned an invalid byte count")
    return output.raw[: size.value]


class CompressedData(_Owned):
    """A native-created blob; arbitrary byte strings are not unsized native blobs."""

    def __init__(self, data, algorithm: Compression = Compression.LZ4, *, library=None):
        library = library or raw.NativeLibrary()
        data, buffer = _input(data)
        handle = raw.LMQ_COMPRESSEDDATA()
        size = raw.SIZE_T()
        check(
            library.LmqCompressData(
                buffer,
                len(data),
                int(Compression(algorithm)),
                C.byref(handle),
                C.byref(size),
            )
        )
        self._own(_OwnedState(library, handle, library.LmqFreeCompressedData))
        original = raw.SIZE_T()
        try:
            check(
                library.LmqGetCompressedDataSize(
                    handle, C.byref(size), C.byref(original)
                )
            )
        except BaseException:
            self.close()
            raise
        self.size, self.original_size = size.value, original.value

    def to_bytes(self) -> bytes:
        with self._state.operation() as handle:
            return C.string_at(handle, self.size)

    def decompress(self) -> bytes:
        output = output_bytes(self.original_size)
        size = raw.SIZE_T(self.original_size)
        with self._state.operation() as handle:
            check(self._state.library.LmqDecompressData(handle, output, C.byref(size)))
        if size.value > self.original_size:
            raise RuntimeError("native decompression returned an invalid byte count")
        return output.raw[: size.value]
