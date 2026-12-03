# SPDX-License-Identifier: MIT
"""Native byte caches; callback/COM/ownership-transfer APIs remain in raw."""

from __future__ import annotations

import ctypes as C
import math
from dataclasses import dataclass
from enum import IntEnum

from . import raw
from ._core import Key, _Owned, _OwnedState, bounded, check, input_bytes, output_bytes


class Compression(IntEnum):
    NONE = 0
    DEFLATE = 0x20
    LZ4 = 0x21
    QAT_DEFLATE = 0x22


@dataclass(frozen=True, slots=True)
class CacheOptions:
    entries: int = 1024
    maximum_data_gb: float = 0.0
    encrypted: bool = False
    compression: Compression = Compression.NONE
    metrics: bool = False
    ttl_eviction: bool = False

    def native(self):
        bounded(self.entries, 0xFFFFFFFF, "cache entries", 1)
        if not math.isfinite(self.maximum_data_gb) or self.maximum_data_gb < 0:
            raise ValueError("maximum_data_gb must be nonnegative and finite")
        value = raw.LMQ_CACHEPARAMETERS()
        value.ParametersSize = C.sizeof(value)
        value.CacheType = raw.LMQ_CACHETYPE_DATA_CACHE
        value.CacheFlags = (
            int(Compression(self.compression))
            | (0x10 if self.encrypted else 0)
            | (0x40 if self.metrics else 0)
            | (0x80 if self.ttl_eviction else 0)
        )
        value.MaxCacheEntries = self.entries
        value.AdvMemoryDisposition = raw.LMQ_CACHE_USER_BUFFER
        value.MaxCacheDataSizeGB = self.maximum_data_gb
        if not math.isfinite(value.MaxCacheDataSizeGB):
            raise OverflowError("maximum_data_gb does not fit a native FLOAT")
        value.ExpectedAvgCompressedSizeFactor = 1.0
        return value


def _entropy(data):
    return None if data is None else Key(data).native(raw.LMQ_ENTROPY)


class Cache(_Owned):
    """Thread-safe byte cache. Caller buffers are copied; close is explicit."""

    def __init__(self, options: CacheOptions | None = None, *, library=None):
        library = library or raw.NativeLibrary()
        handle = raw.LMQ_CACHE()
        parameters = (options or CacheOptions()).native()
        check(library.LmqCreateCache(C.byref(parameters), C.byref(handle)))
        self._prefix = "Cache"
        self._own(_OwnedState(library, handle, library.LmqDestroyCache))

    def _function(self, operation):
        return getattr(self._state.library, "Lmq" + operation + self._prefix + "Entry")

    def insert(
        self,
        key: Key,
        data,
        *,
        entropy: bytes | None = None,
        ttl: float = 0.0,
        sliding: bool = False,
    ):
        if not math.isfinite(ttl) or ttl < 0 or not math.isfinite(C.c_float(ttl).value):
            raise ValueError("TTL must fit a finite nonnegative native FLOAT")
        flags = (raw.LMQ_CACHEENTRY_FLAGS_RELATIVE_TTL if ttl else 0) | (
            raw.LMQ_CACHEENTRY_FLAGS_SLIDING_TTL if sliding else 0
        )
        value = key.native()
        extra = _entropy(entropy)
        data, buffer = input_bytes(data)
        with self._state.operation() as handle:
            return check(
                self._function("Add")(
                    handle,
                    C.byref(value),
                    buffer,
                    len(data),
                    C.byref(extra) if extra is not None else None,
                    flags,
                    ttl,
                )
            )

    def value_size(self, key: Key) -> int:
        value = key.native()
        size = raw.SIZE_T()
        with self._state.operation() as handle:
            check(self._function("Lookup")(handle, C.byref(value), C.byref(size)))
        return size.value

    def get(self, key: Key, *, entropy: bytes | None = None) -> bytes:
        # A concurrent replacement may change size between lookup and retrieval;
        # native errors are returned rather than silently retrying indefinitely.
        value = key.native()
        size = raw.SIZE_T(self.value_size(key))
        output = output_bytes(size.value)
        capacity = size.value
        extra = _entropy(entropy)
        with self._state.operation() as handle:
            check(
                self._function("Retrieve")(
                    handle,
                    C.byref(value),
                    output,
                    C.byref(size),
                    C.byref(extra) if extra is not None else None,
                    None,
                )
            )
        if size.value > capacity:
            raise RuntimeError("native cache returned an invalid byte count")
        return output.raw[: size.value]

    def remove(self, key: Key):
        value = key.native()
        with self._state.operation() as handle:
            return check(self._function("Remove")(handle, C.byref(value)))

    def clear(self, *, remove_extents=False):
        with self._state.operation() as handle:
            return check(
                getattr(self._state.library, "LmqClear" + self._prefix)(
                    handle, int(remove_extents)
                )
            )

    def metrics(self):
        output = (
            raw.LMQ_SEGMENTEDCACHEMETRICS()
            if self._prefix == "SegmentedCache"
            else raw.LMQ_CACHEMETRICS()
        )
        output.MetricsSize = C.sizeof(output)
        with self._state.operation() as handle:
            check(
                getattr(self._state.library, "LmqGet" + self._prefix + "Metrics")(
                    handle, C.byref(output)
                )
            )
        return output

    def add_extent(self, entries: int):
        bounded(entries, 0xFFFFFFFF, "extent entries", 1)
        name = (
            "LmqAdvSegmentedCacheAddExtent"
            if self._prefix == "SegmentedCache"
            else "LmqAdvAddCacheExtent"
        )
        with self._state.operation() as handle:
            return check(getattr(self._state.library, name)(handle, entries))


class SegmentedCache(Cache):
    """Byte cache segmented for RFC 4122 keys, such as hashing.random_key()."""

    def __init__(
        self, options: CacheOptions | None = None, *, segments: int = 4, library=None
    ):
        bounded(segments, 1024, "segments", 1)
        library = library or raw.NativeLibrary()
        handle = raw.LMQ_SEGMENTEDCACHE()
        parameters = (options or CacheOptions()).native()
        check(
            library.LmqCreateSegmentedCache(
                C.byref(parameters),
                raw.LMQ_SEGMENTEDCACHE_KEYTYPE_RFC4122,
                0,
                segments,
                C.byref(handle),
            )
        )
        self._prefix = "SegmentedCache"
        self._own(_OwnedState(library, handle, library.LmqDestroySegmentedCache))
