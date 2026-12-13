"""Regenerate checked-in bindings using bindgen 0.73.x in an x64 MSVC developer shell."""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
from check_api import ROOT, inventory, check

# Entry points that a plug-in DLL exports for LwMQ to call; no LwMQ DLL exports them.
PLUGIN_ENTRY_POINTS = frozenset({"LmqGetGatewayAdapter"})
BINDGEN_VERSIONS = ("0.73.2",)
FEATURES = ("hash", "cache", "storage", "compression", "files", "time", "messaging", "locator")
HEADER_FEATURES = {"api-lwmq-" + name + ".h": name for name in FEATURES if name != "compression"}
HEADER_FEATURES["api-lwmq-segmented-cache.h"] = "cache"
MANUAL = """
// Object-like C macros that bindgen cannot evaluate through Windows SDK macros.
pub const LMQ_CURRENT_API_VERSION: WORD = 1;
pub const LMQ_TIMESTAMP_USE_SYSTEMTIME: ULONG64 = ULONG64::MAX;
pub const LMQ_TIMESTAMP_USE_SYSTEMTIME_PRECISE: ULONG64 = ULONG64::MAX - 1;
pub const LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY: PCLMQ_ENTROPY = ::std::ptr::null();
// Object-like C macros that cast their value: bindgen drops them.
pub const LMQ_PEER_NONE: LMQ_PEER = 0;
pub const LMQ_PEER_ANY: LMQ_PEER = 18446744073709551615;
pub const LMQ_ADDRESS_FORMAT_UNSPECIFIED: LMQ_ADDRESSFORMAT = 0;
pub const LMQ_ADDRESS_FORMAT_IPV4: LMQ_ADDRESSFORMAT = 1;
pub const LMQ_ADDRESS_FORMAT_IPV6: LMQ_ADDRESSFORMAT = 2;
pub const LMQ_ADDRESS_FORMAT_IPC: LMQ_ADDRESSFORMAT = 3;
pub const LMQ_ADDRESS_FORMAT_INPROC: LMQ_ADDRESSFORMAT = 4;
pub const LMQ_ADDRESS_FORMAT_HYPERV: LMQ_ADDRESSFORMAT = 5;
pub const LMQ_ADDRESS_FORMAT_NPIPE: LMQ_ADDRESSFORMAT = 6;
pub const LMQ_ADDRESS_FORMAT_UNIX: LMQ_ADDRESSFORMAT = 7;
pub const LMQ_ADDRESS_FORMAT_WEBSOCKET: LMQ_ADDRESSFORMAT = 8;
pub const LMQ_ADDRESS_FORMAT_BLUETOOTH: LMQ_ADDRESSFORMAT = 9;
pub const LMQ_ADDRESSINFO_FLAG_HOST_NAME: USHORT = 1;
pub const LMQ_ADDRESSINFO_FLAG_UNRESOLVED: USHORT = 2;
pub const LMQ_ADDRESSINFO_FLAG_NAME_NOT_KEPT: USHORT = 4;
pub const LMQ_ADDRESSINFO_HOST_NAME_OFFSET: SIZE_T = 32;
pub const LMQ_ADDRESSINFO_HOST_NAME_CCH: SIZE_T = 104;
// RTL_SIZEOF_THROUGH_FIELD(LMQ_LOCATOR_NODE_INFO, LinkCount): LinkCount is the last field.
pub const LMQ_LOCATOR_NODE_INFO_V1_SIZE: SIZE_T = 72;
"""
POINTER_ALIASES = {"SIZE_T": "usize", "ULONG_PTR": "usize", "UINT_PTR": "usize", "DWORD_PTR": "usize", "LONG_PTR": "isize", "INT_PTR": "isize", "SSIZE_T": "isize"}

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sdk_include", type=Path)
    parser.add_argument("--bindgen", default=shutil.which("bindgen"))
    parser.add_argument("--bindings-input", type=Path, help="Transform an existing unmodified bindgen output")
    parser.add_argument("--check", action="store_true", help="Compare, without changing checked-in files")
    parser.add_argument("--diagnostics", type=Path, default=ROOT / "target/bindgen.log")
    args = parser.parse_args()
    headers, functions, constants, types = inventory(args.sdk_include)
    with tempfile.TemporaryDirectory(prefix="lwmq-rust-bindgen-") as temporary:
        temporary = Path(temporary)
        generated = temporary / "generated.rs"
        bindgen_version = BINDGEN_VERSIONS[-1]
        if args.bindings_input:
            source = args.bindings_input.read_text()
        else:
            if not args.bindgen:
                parser.error("Install bindgen-cli 0.73.2, or pass --bindgen")
            version = subprocess.check_output([args.bindgen, "--version"], text=True).strip()
            if version.removeprefix("bindgen ") not in BINDGEN_VERSIONS:
                parser.error("This generator requires bindgen " + " or ".join(BINDGEN_VERSIONS))
            bindgen_version = version.removeprefix("bindgen ")
            wrapper = temporary / "wrapper.h"
            wrapper.write_text("".join('#include <' + header["name"] + '>\n' for header in headers))
            command = [args.bindgen, str(wrapper), "--allowlist-function", "Lmq.*", "--allowlist-type", "_?L[MQ][QMM]?_.*|P?C?LMQ_.*|LQM_.*|PLQM_.*", "--allowlist-var", "LMQ_.*|LMQ_SEGMENT.*|ACQUIRE_DATA|RELEASE_DATA|E_UNSUPPORTEDCOMPRESSION", "--no-doc-comments", "--with-derive-default", "--merge-extern-blocks", "--no-prepend-enum-name", "--rust-target", "1.85.0", "--rust-edition", "2024", "--output", str(generated), "--", "-x", "c", "-fms-extensions", "-fms-compatibility", "-D_WIN32_WINNT=0x0A00", "-I" + str(args.sdk_include.resolve())]
            command.extend("-I" + directory for directory in os.environ.get("INCLUDE", "").split(";") if directory)
            result = subprocess.run(command, capture_output=True, text=True)
            args.diagnostics.parent.mkdir(parents=True, exist_ok=True)
            args.diagnostics.write_text(result.stdout + result.stderr, encoding="utf-8")
            if result.returncode:
                raise RuntimeError("bindgen failed; inspect " + str(args.diagnostics))
            if result.stderr:
                print("bindgen diagnostics retained: " + str(args.diagnostics))
            source = generated.read_text()
        prefix, body = source.split('unsafe extern "C" {', 1)
        prefix = prefix.replace('unsafe extern "C" fn', 'unsafe extern "system" fn')
        for name, rust in POINTER_ALIASES.items():
            prefix = re.sub(r"pub type " + name + r" = [^;]+;", "pub type " + name + " = " + rust + ";", prefix)
        declarations = re.findall(r"    pub fn (Lmq\w+)\([\s\S]*?;", body)
        signatures = re.findall(r"    pub fn Lmq\w+\([\s\S]*?;", body)
        kept = [(name, signature) for name, signature in zip(declarations, signatures) if name not in PLUGIN_ENTRY_POINTS]
        declarations = [name for name, _ in kept]
        signatures = [signature for _, signature in kept]
        if set(declarations) != set(functions) or len(declarations) != len(functions):
            raise ValueError("Generated declarations differ from the published API")
        groups = {feature: [] for feature in FEATURES}
        coverage = []
        for name, signature in zip(declarations, signatures):
            header = functions[name]
            feature = HEADER_FEATURES[header]
            if feature == "storage" and "KvStore" not in name:
                feature = "compression"
            groups[feature].append(signature)
            coverage.append({"function": name, "header": header, "feature": feature})
        result = prefix + MANUAL
        for feature, signatures in groups.items():
            dll = "storage" if feature == "compression" else feature
            result += '\n#[cfg(feature = "' + feature + '")]\n#[link(name = "api-lwmq-' + dll + '-1-0")]\nunsafe extern "system" {\n' + "\n".join(signatures) + "\n}\n"
        generated.write_text(result)
        subprocess.run([shutil.which("rustfmt") or "rustfmt", "--edition", "2024", str(generated)], check=True)
        metadata = {"target": "x86_64-pc-windows-msvc", "bindgen_version": bindgen_version, "pointer_aliases": POINTER_ALIASES, "exported_functions": coverage, "headers": headers}
        outputs = {ROOT / "lwmq-sys/src/bindings.rs": generated.read_text(), ROOT / "lwmq-sys/api-surface.json": json.dumps(metadata, indent=2) + "\n"}
        for path, content in outputs.items():
            if args.check:
                if path.read_text() != content:
                    raise ValueError("Regenerated content differs: " + str(path))
            else:
                path.write_text(content, encoding="utf-8", newline="\r\n" if path.suffix == ".rs" else "\n")
        check(args.sdk_include)
        if (types | constants) - set(re.findall(r"\b(?:pub (?:type|struct|union|const)|as) (\w+)", outputs[ROOT / "lwmq-sys/src/bindings.rs"])):
            raise ValueError("Regenerated types/constants are incomplete")
        print("Bindings match" if args.check else "Bindings regenerated; review the diff and run the Release tests")

if __name__ == "__main__":
    main()
