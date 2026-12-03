########
Platform
########

LwMQ runs on Windows. The current runtime and SDK packages contain x64
binaries.

Some transports connect processes on the same Windows host. Others connect
hosts through standard network protocols or through hardware such as RDMA
adapters. The ``unix://`` scheme uses Windows Unix domain sockets.

See :doc:`requirements` for operating system and hardware requirements,
and :doc:`../transports/index` for transport-specific prerequisites.
