# SPDX-License-Identifier: MIT
"""Run with the LwMQ SDK and the Python projection."""

from lwmq.compression import CompressedData, Compression, Workspace, decompress

print("\nLwMQ Python compression example\n")
data = b"image metadata " * 1024
with CompressedData(data, Compression.LZ4) as blob:
    assert blob.decompress() == data
    print("Blob bytes:", blob.size, "Original bytes:", blob.original_size)
with Workspace(Compression.DEFLATE) as workspace:
    encoded = workspace.compress(data, capacity=len(data) * 2 + 4096)
assert decompress(encoded, Compression.DEFLATE, capacity=len(data)) == data
