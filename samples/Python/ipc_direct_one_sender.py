# SPDX-License-Identifier: MIT
"""Run the two-process IPC Direct example with one sender."""

from ipc_direct import run_pair


if __name__ == "__main__":
    run_pair(many=False)
