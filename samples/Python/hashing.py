# SPDX-License-Identifier: MIT
"""Run with the LwMQ SDK and the Python projection."""

from lwmq import hashing

print("\nLwMQ Python hashing example\n")
data = b"image-viewer command"
key = hashing.random_key()
print("Key:", hashing.guid_string(key))
print("Hash:", hashing.hex_encode(hashing.hash128(data)))
with hashing.ProtectedKey(key) as protected, hashing.HmacContext(protected) as context:
    tag = context.compute(data)
    context.verify(data, tag)
    print("Authentication verified.")
