# SPDX-License-Identifier: MIT
"""Run with the LwMQ SDK and the Python projection."""

from pathlib import Path
from tempfile import TemporaryDirectory

from lwmq import hashing
from lwmq.storage import Compression, Store, StoreOptions

print("\nLwMQ Python storage example\n")
key = hashing.random_key()
with TemporaryDirectory(prefix="lwmq-example-") as folder:
    path = Path(folder) / "state.kv"
    with Store(path) as store:
        store.insert(key, b"viewer state", Compression.LZ4)
    with Store(path, StoreOptions(read_only=True)) as store:
        print(store.get(key).decode())
