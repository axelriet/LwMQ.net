# SPDX-License-Identifier: MIT
"""Run with the LwMQ SDK and the Python projection."""

from lwmq import cache, hashing

print("\nLwMQ Python cache example\n")
key = hashing.random_key()
for cache_type in (cache.Cache, cache.SegmentedCache):
    with cache_type(cache.CacheOptions(entries=128, metrics=True)) as values:
        values.insert(key, b"cached pixels")
        print(cache_type.__name__ + ":", values.get(key).decode())
        values.remove(key)
