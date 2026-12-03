# SPDX-License-Identifier: MIT
"""Native monotonic ticks and FILETIME interval conversion."""

from . import raw


def tick(*, library=None) -> int:
    return (library or raw.NativeLibrary()).LmqGetTickCountNs()


def elapsed_ns(then: int, now: int | None = None, *, library=None) -> int:
    from ._core import bounded

    bounded(then, 0xFFFFFFFFFFFFFFFF, "tick")
    api = library or raw.NativeLibrary()
    if now is None:
        return api.LmqTimeElapsedNsSince(then)
    bounded(now, 0xFFFFFFFFFFFFFFFF, "tick")
    return api.LmqTimeElapsedNs(then, now)


def elapsed_filetime(then: int, now: int, *, library=None) -> int:
    """Return the interval in native 100-nanosecond FILETIME units."""
    import ctypes as C

    from ._core import bounded

    bounded(then, 0xFFFFFFFFFFFFFFFF, "FILETIME")
    bounded(now, 0xFFFFFFFFFFFFFFFF, "FILETIME")
    start = raw.FILETIME(then & 0xFFFFFFFF, then >> 32)
    end = raw.FILETIME(now & 0xFFFFFFFF, now >> 32)
    return (library or raw.NativeLibrary()).LmqTimeElapsed(C.byref(start), C.byref(end))
