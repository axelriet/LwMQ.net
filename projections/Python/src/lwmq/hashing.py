# SPDX-License-Identifier: MIT
"""Native checksums, encodings, keys, and LwMQ authentication.

The HMAC-named native functions are LwMQ's own construction, not standard HMAC.
"""

from __future__ import annotations

import ctypes as C
import threading
import weakref

from . import raw
from ._core import Key, check, input_bytes, output_bytes, wide


def _library(library):
    return library if library is not None else raw.NativeLibrary()


def _digest(name, type_, data, library):
    data, buffer = input_bytes(data)
    if not data:
        raise ValueError("input must not be empty")
    result = type_()
    check(getattr(_library(library), name)(buffer, len(data), C.byref(result)))
    return result.value


def crc16(data, *, library=None):
    return _digest("LmqBytesToCrc16", raw.UINT16, data, library)


def crc32(data, *, library=None):
    return _digest("LmqBytesToCrc32", raw.UINT32, data, library)


def crc64(data, *, library=None):
    return _digest("LmqBytesToCrc64", raw.UINT64, data, library)


def hash64(data, *, library=None):
    return _digest("LmqBytesToHash64", raw.UINT64, data, library)


def hash128(data, *, library=None) -> bytes:
    data, buffer = input_bytes(data)
    if not data:
        raise ValueError("input must not be empty")
    result = raw.aligned_value(raw.LMQ_HASH)
    check(_library(library).LmqBytesToHash(buffer, len(data), C.byref(result)))
    return bytes(result)


def random_key(*, library=None) -> Key:
    value = raw.aligned_value(raw.LMQ_KEY)
    check(_library(library).LmqMakeRfc4122Key(C.byref(value)))
    return Key(bytes(value))


def random_entropy(*, library=None) -> bytes:
    value = raw.aligned_value(raw.LMQ_ENTROPY)
    check(_library(library).LmqMakeEntropy(C.byref(value)))
    return bytes(value)


def key_from_data(data, *, library=None) -> Key:
    data, buffer = input_bytes(data)
    if not data:
        raise ValueError("input must not be empty")
    value = raw.aligned_value(raw.LMQ_KEY)
    check(_library(library).LmqBytesToKey(buffer, len(data), C.byref(value)))
    return Key(bytes(value))


def key_from_text(text: str, *, library=None) -> Key:
    buffer = wide(text)
    if len(buffer) == 1:
        raise ValueError("input must not be empty")
    value = raw.aligned_value(raw.LMQ_KEY)
    check(_library(library).LmqStringToKeyW(buffer, len(buffer), C.byref(value)))
    return Key(bytes(value))


def guid_string(key: Key, *, braced=False, library=None) -> str:
    value = key.native()
    output = C.create_string_buffer(39 if braced else 37)
    function = (
        _library(library).LmqGuidToBracedStringA
        if braced
        else _library(library).LmqGuidToStringA
    )
    function(C.cast(C.byref(value), C.POINTER(raw.GUID)), C.cast(output, raw.PCHAR))
    return output.value.decode("ascii")


def hex_encode(data, *, library=None) -> str:
    data, buffer = input_bytes(data)
    if not data:
        return ""
    output = output_bytes(len(data) * 2 + 1)
    _library(library).LmqBytesToHexStringA(buffer, len(data), C.cast(output, raw.PCHAR))
    return output.value.decode("ascii")


def base64_encode(data, *, library=None) -> str:
    data, buffer = input_bytes(data)
    if not data:
        return ""
    size = raw.SIZE_T(raw.LmqInputSizeToBase64BufferSize(len(data)))
    output = output_bytes(size.value)
    check(_library(library).LmqBytesToBase64(buffer, len(data), output, C.byref(size)))
    return output.raw[: size.value].decode("ascii")


def base64_decode(text: str, *, library=None) -> bytes:
    encoded = text.encode("ascii")
    if not encoded:
        return b""
    _, buffer = input_bytes(encoded)
    size = raw.SIZE_T(raw.LmqBase64BufferSizeToMaxOutputSize(len(encoded)))
    output = output_bytes(size.value)
    check(
        _library(library).LmqBase64ToBytes(buffer, len(encoded), output, C.byref(size))
    )
    return output.raw[: size.value]


class ProtectedKey:
    """Process-protected native key storage, erased on close."""

    def __init__(self, key: Key, *, library=None):
        self.library = _library(library)
        self._key = key.native()
        self._closed = False
        self._lock = threading.RLock()
        try:
            check(self.library.LmqProtectKey(C.byref(self._key)))
        except BaseException:
            self.library.LmqEraseKey(C.byref(self._key))
            raise
        self._finalizer = weakref.finalize(
            self, self.library.LmqEraseKey, C.byref(self._key)
        )

    def unprotect(self) -> Key:
        with self._lock:
            if self._closed:
                raise ValueError("the protected key is closed")
            value = raw.aligned_value(raw.LMQ_KEY)
            try:
                check(self.library.LmqUnprotectKey(C.byref(self._key), C.byref(value)))
                return Key(bytes(value))
            finally:
                check(self.library.LmqEraseKey(C.byref(value)))

    def close(self):
        with self._lock:
            if not self._closed:
                check(self.library.LmqEraseKey(C.byref(self._key)))
                self._closed = True
                self._finalizer.detach()

    def __enter__(self):
        return self

    def __exit__(self, *args):
        self.close()


def _destroy_context(library, context):
    try:
        check(library.LmqDestroyHMACEx(C.byref(context)))
    finally:
        C.memset(C.addressof(context), 0, C.sizeof(context))


class HmacContext:
    """Reusable authentication context in aligned native storage."""

    def __init__(self, key: Key | ProtectedKey, *, library=None):
        self.library = _library(library)
        self._context = raw.aligned_value(raw.LMQ_HMAC_CONTEXT)
        self._lock = threading.RLock()
        self._closed = False
        protected = isinstance(key, ProtectedKey)
        try:
            if protected:
                with key._lock:
                    if key._closed:
                        raise ValueError("the protected key is closed")
                    check(
                        self.library.LmqInitHMACEx(
                            C.byref(key._key), 1, C.byref(self._context)
                        )
                    )
            else:
                value = key.native()
                try:
                    check(
                        self.library.LmqInitHMACEx(
                            C.byref(value), 0, C.byref(self._context)
                        )
                    )
                finally:
                    check(self.library.LmqEraseKey(C.byref(value)))
        except BaseException:
            _destroy_context(self.library, self._context)
            raise
        self._finalizer = weakref.finalize(
            self, _destroy_context, self.library, self._context
        )

    def compute(self, data) -> bytes:
        data, buffer = input_bytes(data)
        if not data:
            raise ValueError("input must not be empty")
        with self._lock:
            if self._closed:
                raise ValueError("the authentication context is closed")
            result = raw.aligned_value(raw.LMQ_HMAC)
            check(
                self.library.LmqComputeHMACEx(
                    buffer, len(data), C.byref(self._context), C.byref(result)
                )
            )
            return bytes(result)

    def verify(self, data, tag: bytes):
        data, buffer = input_bytes(data)
        if not data:
            raise ValueError("input must not be empty")
        expected = Key(tag).native(raw.LMQ_HMAC)
        with self._lock:
            if self._closed:
                raise ValueError("the authentication context is closed")
            check(
                self.library.LmqVerifyHMACEx(
                    buffer, len(data), C.byref(self._context), C.byref(expected)
                )
            )

    def close(self):
        with self._lock:
            if not self._closed:
                _destroy_context(self.library, self._context)
                self._closed = True
                self._finalizer.detach()

    def __enter__(self):
        return self

    def __exit__(self, *args):
        self.close()


def compute_hmac(data, key: Key | ProtectedKey, *, library=None) -> bytes:
    with HmacContext(key, library=library) as context:
        return context.compute(data)


def verify_hmac(data, key: Key | ProtectedKey, tag: bytes, *, library=None):
    with HmacContext(key, library=library) as context:
        context.verify(data, tag)
