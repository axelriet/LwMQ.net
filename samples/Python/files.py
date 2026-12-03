# SPDX-License-Identifier: MIT
"""Run with the LwMQ SDK and the Python projection."""

from pathlib import Path
from tempfile import TemporaryDirectory

from lwmq.files import CryptoProvider, hash_file, size

print("\nLwMQ Python files example\n")
with TemporaryDirectory(prefix="lwmq-example-") as folder:
    path = Path(folder) / "frame.bin"
    path.write_bytes(b"example frame")
    with CryptoProvider() as provider:
        digest, count = provider.hash(path)
        # An existing compatible HCRYPTPROV can also be borrowed. It stays owned
        # by its caller and must remain live for the whole call.
        assert hash_file(path, provider=provider.handle) == (digest, count)
    print("File bytes:", size(path), "SHA-256:", digest.hex())
