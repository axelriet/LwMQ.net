# SPDX-License-Identifier: MIT
"""Unicode file operations and reusable or borrowed CryptoAPI providers."""

from __future__ import annotations

import ctypes as C
import math
import weakref
from dataclasses import dataclass
from enum import IntEnum

from . import raw
from ._core import bounded, check, timeout_ms, wide


class HashAlgorithm(IntEnum):
    SHA1 = 0x8004
    SHA256 = 0x800C
    SHA384 = 0x800D
    SHA512 = 0x800E


def size(path, *, library=None) -> int:
    output = raw.ULONGLONG()
    check(
        (library or raw.NativeLibrary()).LmqGetFileSizeBytes(
            wide(path), C.byref(output)
        )
    )
    return output.value


@dataclass(frozen=True, slots=True)
class CleanupOptions:
    flags: int = 0
    minimum_age: float = 0.0
    timeout: float | None = None


def cleanup(
    path,
    patterns: str | None = None,
    options: CleanupOptions | None = None,
    *,
    library=None,
):
    """Delete selected files. Choose the directory and deletion flags explicitly."""
    options = options or CleanupOptions()
    if not math.isfinite(options.minimum_age) or options.minimum_age < 0:
        raise ValueError("minimum age must be nonnegative and finite")
    age = bounded(
        math.floor(options.minimum_age * 10_000_000), 0xFFFFFFFFFFFFFFFF, "minimum age"
    )
    bounded(options.flags, 0xFFFFFFFF, "cleanup flags")
    output = raw.LMQ_CLEANUPFILES_STATS()
    check(
        (library or raw.NativeLibrary()).LmqCleanupFiles(
            wide(path),
            wide(patterns) if patterns is not None else None,
            age,
            options.flags,
            timeout_ms(options.timeout),
            C.byref(output),
        )
    )
    return output


def _crypto():
    dll = C.WinDLL("advapi32.dll", winmode=0x800, use_last_error=True)
    dll.CryptAcquireContextW.argtypes = [
        C.POINTER(C.c_size_t),
        C.c_void_p,
        C.c_void_p,
        C.c_uint32,
        C.c_uint32,
    ]
    dll.CryptAcquireContextW.restype = C.c_int32
    dll.CryptReleaseContext.argtypes = [C.c_size_t, C.c_uint32]
    dll.CryptReleaseContext.restype = C.c_int32
    return dll


class CryptoProvider:
    """Owned ephemeral RSA/AES provider. It creates no persistent key container."""

    def __init__(self):
        import threading

        self._lock = threading.RLock()
        self._dll = _crypto()
        handle = C.c_size_t()
        if not self._dll.CryptAcquireContextW(
            C.byref(handle), None, None, 24, 0xF0000000
        ):
            raise C.WinError(C.get_last_error())
        self._handle = handle.value
        self._finalizer = weakref.finalize(
            self, self._dll.CryptReleaseContext, self._handle, 0
        )

    @property
    def handle(self) -> int:
        """Unsafe borrowed HCRYPTPROV. Its owner must remain open while it is used."""
        with self._lock:
            if not self._handle:
                raise ValueError("the provider is closed")
            return self._handle

    def hash(self, path, algorithm=HashAlgorithm.SHA256, *, library=None):
        with self._lock:
            return hash_file(path, algorithm, provider=self.handle, library=library)

    def close(self):
        with self._lock:
            if self._handle:
                if not self._dll.CryptReleaseContext(self._handle, 0):
                    raise C.WinError(C.get_last_error())
                self._handle = 0
                self._finalizer.detach()

    def __enter__(self):
        return self

    def __exit__(self, *args):
        self.close()


def hash_file(
    path,
    algorithm=HashAlgorithm.SHA256,
    *,
    provider: CryptoProvider | int | None = None,
    library=None,
) -> tuple[bytes, int]:
    """Return (digest, file_size). A supplied HCRYPTPROV is borrowed, not released.

    A raw provider must be a compatible live CryptoAPI handle for the whole call.
    Use CryptoProvider.hash for a lifetime-protected owned provider.
    """
    if isinstance(provider, CryptoProvider):
        return provider.hash(path, algorithm, library=library)
    if provider is None:
        with CryptoProvider() as owned:
            return owned.hash(path, algorithm, library=library)
    bounded(provider, 0xFFFFFFFFFFFFFFFF, "HCRYPTPROV", 1)
    output = (raw.BYTE * 64)()
    length, file_size = raw.UINT32(64), raw.ULONGLONG()
    check(
        (library or raw.NativeLibrary()).LmqHashFile(
            wide(path),
            provider,
            int(HashAlgorithm(algorithm)),
            output,
            C.byref(length),
            C.byref(file_size),
        )
    )
    if length.value > len(output):
        raise RuntimeError("native file hash returned an invalid byte count")
    return bytes(output[: length.value]), file_size.value
