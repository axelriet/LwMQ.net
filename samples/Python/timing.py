# SPDX-License-Identifier: MIT
"""Run with the LwMQ SDK and the Python projection."""

from lwmq import time

print("\nLwMQ Python timing example\n")
then = time.tick()
print("Elapsed ns:", time.elapsed_ns(then))
