"""Check the Rust projection against an installed SDK's published C headers."""
import argparse
import hashlib
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]

def inventory(directory):
    headers = []
    functions = {}
    constants = set()
    types = set()
    for path in sorted(directory.glob("api-lwmq-*.h")):
        text = path.read_text(encoding="utf-8-sig")
        text = re.sub(r"/\*.*?\*/|//[^\n]*", "", text, flags=re.S)
        names = re.findall(r"^\s*LMQAPI(?:_\w+|_\([^)]*\))?\s*\n\s*(Lmq\w+)\s*\(", text, re.M)
        for name in names:
            if name in functions:
                raise ValueError("Duplicate export: " + name)
            functions[name] = path.name
        constants.update(set(re.findall(r"^#define\s+(LMQ_\w+)\b", text, re.M)) - {"LMQ_NOEXCEPT"})
        # Only names introduced by a typedef, not opaque struct tags or parameter names.
        declarations = []
        for match in re.finditer(r"\btypedef\b", text):
            depth = 0
            for index in range(match.end(), len(text)):
                character = text[index]
                if character in "{(": depth += 1
                elif character in "})": depth -= 1
                elif character == ";" and depth == 0:
                    declarations.append(text[match.start():index + 1])
                    break
        for declaration in declarations:
            tail = declaration[declaration.rfind("}") + 1:] if "}" in declaration else declaration
            if "(*" in tail or "CALLBACK*" in tail:
                types.update(re.findall(r"\*\s*((?:P?C?LMQ|LQM|PLQM)_\w+)\s*\)", tail))
            else:
                types.update(re.findall(r"\b((?:P?C?LMQ|LQM|PLQM)_\w+)\b(?=\s*[,;])", tail))
        types.discard("LMQ_NOEXCEPT")
        headers.append({"name": path.name, "sha256": hashlib.sha256(path.read_bytes()).hexdigest()})
    if not headers or not functions:
        raise ValueError("No published LwMQ API headers found")
    return headers, functions, constants, types

def check(directory):
    headers, functions, constants, types = inventory(directory)
    surface = json.loads((ROOT / "lwmq-sys/api-surface.json").read_text())
    bindings = (ROOT / "lwmq-sys/src/bindings.rs").read_text()
    actual = set(re.findall(r"pub fn (Lmq\w+)\(", bindings))
    recorded = {item["function"]: item["header"] for item in surface["exported_functions"]}
    if actual != set(functions) or recorded != functions:
        raise ValueError(f"Export mismatch: missing={set(functions) - actual}, extra={actual - set(functions)}")
    declared = set(re.findall(r"pub (?:type|struct|union|enum|const) (\w+)", bindings))
    declared.update(re.findall(r"pub use [^;]+ as (\w+);", bindings))
    missing = (types | constants) - declared
    if missing:
        raise ValueError("Missing SDK types/constants: " + ", ".join(sorted(missing)))
    if surface["headers"] != headers:
        raise ValueError("SDK header hashes changed; regenerate and review the projection")
    exports_test = (ROOT / "lwmq/tests/exports.rs").read_text()
    if any("sys::" + name + " as" not in exports_test for name in functions):
        raise ValueError("The runtime export-resolution test is incomplete")
    print(f"API coverage: {len(functions)} exports, {len(types)} typedefs, {len(constants)} constants, {len(headers)} header hashes")

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sdk_include", type=Path)
    check(parser.parse_args().sdk_include)
