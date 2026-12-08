# SPDX-License-Identifier: MIT
"""Read the checked-in native ABI declarations; does not require Clang at use time."""

import json
import re
from pathlib import Path


def build_model(root: Path):
    ROOT = root
    s = (ROOT / "Rust/lwmq-sys/src/bindings.rs").read_text()
    aliases = dict(re.findall(r"pub type (\w+)\s*=\s*([\s\S]*?);(?=\s*(?:\n|$))", s))
    for source, target in re.findall(r"pub use self::(\w+) as (\w+);", s):
        aliases[target] = source
    structs = {}
    for m in re.finditer(r"pub (struct|union) (\w+) \{([^}]+)\}", s):
        kind, name, body = m.groups()
        if name == "__BindgenBitfieldUnit":
            continue
        # Explicit padding that bindgen adds for over-aligned members: the
        # following offsets and the alignment carry it.
        fields = [
            field
            for field in re.findall(r"pub (\w+): ([^\n]+),", body)
            if not field[0].startswith("__bindgen_padding_")
        ]
        size = re.search(
            r"size_of::<\s*" + re.escape(name) + r"\s*,?\s*>\(\)\s*- (\d+)usize", s
        )
        align = re.search(
            r"align_of::<\s*" + re.escape(name) + r"\s*,?\s*>\(\)\s*- (\d+)usize", s
        )
        offsets = {
            field: int(number)
            for field, number in re.findall(
                r'\["Offset of field: '
                + re.escape(name)
                + r'::(\w+)"\]\s*\[::std::mem::offset_of!\('
                + re.escape(name)
                + r",\s*\w+\)\s*- (\d+)usize\]",
                s,
            )
        }
        opaque = name.startswith("_OPAQUE_") or (
            not fields and re.search(r"_unused:\s*\[u8;\s*0\]", body) is not None
        )
        assert opaque or (size and align), name
        if len(fields) == 1:
            offsets = {fields[0][0]: 0}
        if kind == "union":
            offsets = {field: 0 for field, _ in fields}
        if name.startswith("_LMQ_WIREHEADER__"):
            offsets = {field: 0 for field, _ in fields}
        structs[name] = {
            "kind": kind,
            "fields": fields,
            "size": int(size[1]) if size else 0,
            "alignment": int(align[1]) if align else 1,
            "offsets": offsets,
        }
    # bindgen asserts no offset for a trailing anonymous member: it ends the
    # structure, so it starts at the size minus its own size (ctypes and the C#
    # layout tests check the result).
    for name, layout in structs.items():
        if layout["fields"] and layout["fields"][-1][0].startswith("__bindgen_anon_"):
            field, type_ = layout["fields"][-1]
            if field not in layout["offsets"] and type_ in structs:
                layout["offsets"][field] = layout["size"] - structs[type_]["size"]
    callbacks = {}
    for name, signature in list(aliases.items()):
        if 'extern "system" fn' not in signature:
            continue
        m = re.search(r"fn\((.*?)\)\s*(?:-> ([\w:]+))?", signature, re.DOTALL)
        assert m, name
        callbacks[name] = {
            "arguments": re.findall(r"(\w+): ([^,\n]+)", m[1]),
            "result": m[2] or "void",
        }
        del aliases[name]
    functions = []
    for m in re.finditer(
        r'#\[cfg\(feature = "(\w+)"\)\]\s*#\[link\(name = "([^"]+)"\)\]\s*unsafe extern "system" \{([\s\S]*?)\n\}',
        s,
    ):
        feature, dll, body = m.groups()
        for fn in re.finditer(
            r"pub fn (\w+)\((.*?)\)\s*(?:-> (\w+))?;", body, re.DOTALL
        ):
            name, arguments, result = fn.groups()
            functions.append(
                {
                    "name": name,
                    "feature": feature,
                    "dll": dll,
                    "arguments": re.findall(r"(\w+): ([^,\n]+)", arguments),
                    "result": result or "void",
                }
            )
    surface = json.loads((ROOT / "Rust/lwmq-sys/api-surface.json").read_text())
    expected = {item["function"] for item in surface["exported_functions"]}
    assert {item["name"] for item in functions} == expected, "ABI export inventory differs"
    assert len(functions) == len(expected), "Duplicate ABI exports"
    constants = []
    for name, type_, value in re.findall(r"pub const (\w+): ([^=;]+) = ([^;]+);", s):
        if re.fullmatch(r"-?\d+", value.strip()):
            constants.append({"name": name, "type": type_.strip(), "value": int(value)})
    constants += [
        {"name": "LMQ_TIMESTAMP_USE_SYSTEMTIME", "type": "ULONG64", "value": 2**64 - 1},
        {
            "name": "LMQ_TIMESTAMP_USE_SYSTEMTIME_PRECISE",
            "type": "ULONG64",
            "value": 2**64 - 2,
        },
    ]
    assert len({x["name"] for x in constants}) == len(constants)
    bitfields = {}
    for impl in re.finditer(r"impl (\w+) \{(.*?)\n\}", s, re.DOTALL):
        fields = {}
        for getter in re.finditer(
            r"pub fn (\w+)\(&self\) -> BYTE \{(.*?)\n    \}", impl[2], re.DOTALL
        ):
            bits = re.search(
                r"self\._bitfield_1\.get(?:_const::<|\()(\d+)usize, (\d+)u8", getter[2]
            )
            if bits:
                fields[getter[1]] = {"offset": int(bits[1]), "width": int(bits[2])}
        if fields:
            bitfields[impl[1]] = fields
    model = {
        "bitfields": bitfields,
        "target": "x86_64-pc-windows-msvc",
        "aliases": aliases,
        "structures": structs,
        "callbacks": callbacks,
        "functions": functions,
        "constants": constants,
        "headers": json.loads((ROOT / "Rust/lwmq-sys/api-surface.json").read_text())[
            "headers"
        ],
    }
    return model
