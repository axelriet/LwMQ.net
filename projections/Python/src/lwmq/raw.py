# SPDX-License-Identifier: MIT
"""Unsafe ctypes bindings for messaging, cache, storage/compression, hashing, files and time.

Raw calls retain every native ownership, capacity, alignment and callback rule.
Keep callback objects/context alive and catch exceptions inside callbacks.
"""

from __future__ import annotations

import ctypes as C
import json
import os
import re
import struct
import sys
import sysconfig
import threading
from pathlib import Path

if sys.version_info < (3, 13):
    raise ImportError(
        "LwMQ requires Python 3.13 or later for explicit ctypes alignment"
    )

_MODEL = json.loads(Path(__file__).with_name("_abi.json").read_text(encoding="utf-8"))
_PRIMITIVES = {
    "void": None,
    "usize": C.c_size_t,
    "isize": C.c_ssize_t,
    "f32": C.c_float,
    "u8": C.c_uint8,
    "u16": C.c_uint16,
    "u32": C.c_uint32,
    "u64": C.c_uint64,
    "i8": C.c_int8,
    "i16": C.c_int16,
    "i32": C.c_int32,
    "i64": C.c_int64,
    "::std::os::raw::c_void": None,
    "::std::os::raw::c_char": C.c_int8,
    "::std::os::raw::c_uchar": C.c_uint8,
    "::std::os::raw::c_short": C.c_int16,
    "::std::os::raw::c_ushort": C.c_uint16,
    "::std::os::raw::c_int": C.c_int32,
    "::std::os::raw::c_uint": C.c_uint32,
    "::std::os::raw::c_long": C.c_int32,
    "::std::os::raw::c_ulong": C.c_uint32,
    "::std::os::raw::c_longlong": C.c_int64,
    "::std::os::raw::c_ulonglong": C.c_uint64,
}
_TYPES = dict(_PRIMITIVES)
_READY: set[str] = set()
_VALUE_TYPES = {"_LMQ_KEY", "_LMQ_HASH", "_LMQ_ENTROPY", "_LMQ_HMAC"}
for _name, _layout in _MODEL["structures"].items():
    _TYPES[_name] = type(
        _name,
        (C.Union if _layout["kind"] == "union" else C.Structure,),
        {"_layout_": "ms", "_align_": _layout["alignment"]},
    )


def _pointer_target(name):
    name = name.strip()
    if name in _MODEL["structures"]:
        return _TYPES[name]
    if name in _MODEL["aliases"]:
        return _pointer_target(_MODEL["aliases"][name])
    return _resolve(name)


def _resolve(name):
    name = name.strip()
    if name.startswith(("*mut ", "*const ")):
        target = _pointer_target(name.split(" ", 1)[1])
        return C.c_void_p if target is None else C.POINTER(target)
    if name in _PRIMITIVES:
        return _PRIMITIVES[name]
    if name in _READY:
        return _TYPES[name]
    if name in _MODEL["aliases"]:
        result = _resolve(_MODEL["aliases"][name])
    elif name in _MODEL["callbacks"]:
        callback = _MODEL["callbacks"][name]
        convention = getattr(C, "WINFUNCTYPE", C.CFUNCTYPE)
        result = convention(
            _resolve(callback["result"]),
            *[_resolve(type_) for _, type_ in callback["arguments"]],
        )
    elif name in _MODEL["structures"]:
        layout = _MODEL["structures"][name]
        result = _TYPES[name]
        # A flat 16-byte ABI view avoids ctypes' unsupported by-value unions.
        # All native union views still exist as their own raw ctypes types.
        if name in _VALUE_TYPES:
            result._fields_ = [("__bindgen_anon_1", C.c_uint8 * 16)]
        else:
            result._fields_ = [
                (field, _resolve(type_)) for field, type_ in layout["fields"]
            ]
    elif name.startswith("__BindgenBitfieldUnit<"):
        return C.c_uint8
    else:
        array = re.fullmatch(r"\[(.*);\s*(\d+)(?:usize)?\]", name)
        if array is None:
            raise ImportError("Unsupported LwMQ ABI type: " + name)
        return _resolve(array[1]) * int(array[2])
    _TYPES[name] = result
    _READY.add(name)
    return result


for _name in [*_MODEL["structures"], *_MODEL["aliases"], *_MODEL["callbacks"]]:
    globals()[_name] = _resolve(_name)
for _constant in _MODEL["constants"]:
    globals()[_constant["name"]] = _constant["value"]


def _bitfield(offset, width):
    mask = (1 << width) - 1

    def get(value):
        return (value._bitfield_1 >> offset) & mask

    def set_(value, bits):
        if not isinstance(bits, int) or not 0 <= bits <= mask:
            raise ValueError("Wire bit field is outside its declared range")
        value._bitfield_1 = (value._bitfield_1 & ~(mask << offset)) | (bits << offset)

    return property(get, set_)


for _name, _fields in _MODEL["bitfields"].items():
    for _field, _bits in _fields.items():
        setattr(_TYPES[_name], _field, _bitfield(_bits["offset"], _bits["width"]))


LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY = None


def aligned_value(type_):
    """Allocate a ctypes value with its native alignment, retaining its backing."""
    alignment = C.alignment(type_)
    size = C.sizeof(type_)
    if size > sys.maxsize - alignment:
        raise OverflowError("Native value allocation is too large")
    backing = C.create_string_buffer(size + alignment - 1)
    offset = (-C.addressof(backing)) & (alignment - 1)
    result = type_.from_buffer(backing, offset)
    result._aligned_backing = backing
    return result


def check_layouts() -> None:
    """Validate size, alignment, and every published field offset before calls."""
    if struct.calcsize("P") != 8:
        raise RuntimeError("LwMQ requires a 64-bit Python process")
    for name, layout in _MODEL["structures"].items():
        type_ = _TYPES[name]
        if (
            C.sizeof(type_) != layout["size"]
            or C.alignment(type_) != layout["alignment"]
        ):
            raise RuntimeError("LwMQ ABI size/alignment mismatch: " + name)
        for field, offset in layout["offsets"].items():
            if getattr(type_, field).offset != offset:
                raise RuntimeError(
                    "LwMQ ABI field offset mismatch: " + name + "." + field
                )
    for name in _VALUE_TYPES | {"_LMQ_HMAC_CONTEXT"}:
        if C.addressof(aligned_value(_TYPES[name])) % 16:
            raise RuntimeError("ctypes did not allocate a 16-byte aligned " + name)


check_layouts()
_FUNCTIONS = {item["name"]: item for item in _MODEL["functions"]}
_ALIASES = {
    "LmqStringToKey": "LmqStringToKeyW",
    "LmqGuidToString": "LmqGuidToStringW",
    "LmqGuidToBracedString": "LmqGuidToBracedStringW",
    "LmqAreEqualStringGuids": "LmqAreEqualStringGuidsW",
    "LmqBytesToHexString": "LmqBytesToHexStringW",
}


class NativeLibrary:
    """Lazily load only the native components used by an application.

    Use the installed runtime by default. To test a specific build, pass
    its trusted absolute DLL directory. Raw function attributes preserve C
    names and HRESULTs.
    """

    def __init__(self, directory: str | os.PathLike | None = None):
        if (
            os.name != "nt"
            or sysconfig.get_platform() != "win-amd64"
            or struct.calcsize("P") != 8
        ):
            raise OSError("LwMQ needs Windows x64 and matching x64 runtime DLLs")
        selected = (
            directory if directory is not None else os.environ.get("LWMQ_DLL_DIR")
        )
        if selected is not None and not Path(selected).is_absolute():
            raise ValueError("The DLL directory must be a trusted absolute path")
        self.directory = Path(selected) if selected is not None else None
        if self.directory is not None and not self.directory.is_dir():
            raise FileNotFoundError(self.directory)
        self._dlls = {}
        self._functions = {}
        self._lock = threading.RLock()

    @property
    def exports(self) -> tuple[str, ...]:
        return tuple(_FUNCTIONS)

    def __getattr__(self, name):
        name = _ALIASES.get(name, name)
        if name not in _FUNCTIONS:
            raise AttributeError(name)
        with self._lock:
            if name in self._functions:
                return self._functions[name]
            metadata = _FUNCTIONS[name]
            dll_name = metadata["dll"] + ".dll"
            if dll_name not in self._dlls:
                path = (
                    str(self.directory / dll_name)
                    if self.directory is not None
                    else dll_name
                )
                # Search the DLL's own directory and Windows safe directories,
                # never the current working directory or an implicit relative path.
                flags = 0x1100 if self.directory is not None else 0x1000
                try:
                    self._dlls[dll_name] = C.WinDLL(path, winmode=flags)
                except OSError as error:
                    raise OSError(
                        "Cannot load "
                        + path
                        + ". Install the matching LwMQ runtime."
                    ) from error
            function = getattr(self._dlls[dll_name], name)
            function.restype = _resolve(metadata["result"])
            function.argtypes = [_resolve(type_) for _, type_ in metadata["arguments"]]
            self._functions[name] = function
            return function


def LmqInputSizeToBase64BufferSize(size: int) -> int:
    if not isinstance(size, int) or size < 0 or size > (sys.maxsize - 2):
        raise OverflowError("Base64 input size is outside the supported range")
    result = ((size + 2) // 3) * 4
    if result > sys.maxsize:
        raise OverflowError("Base64 output size is outside the supported range")
    return result


def LmqBase64BufferSizeToMaxOutputSize(size: int) -> int:
    if not isinstance(size, int) or size < 0 or size > sys.maxsize // 3:
        raise OverflowError("Base64 input size is outside the supported range")
    return size * 3 // 4


def LmqPointerToCompressedData(pointer):
    """Unsafe cast only; it does not validate an unsized native blob."""
    return C.cast(pointer, _TYPES["LMQ_COMPRESSEDDATA"])
