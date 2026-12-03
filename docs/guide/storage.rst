############################
Persistent Key-Value Storage
############################

The storage component provides a persistent key-value store. Keys are
128-bit ``LMQ_KEY`` values. Values are byte buffers, with optional LZ4 or
Deflate compression. Deflate compression stores a raw DEFLATE stream, without
a zlib or gzip header.

Open or create a store with ``LmqOpenKvStore()``. Use the returned handle to
add, look up, retrieve, or delete entries. Close it with
``LmqCloseKvStore()``. ``MaximumSizeBytes`` is the maximum size of the memory
map of the store, and limits the backing file. The store does not reserve
this size on disk: the backing file grows as entries are written. The
``LMQ_KVSTORE_USE_NTFS_SPARSE_FILE`` creation flag marks the backing file as
sparse.

Only one store handle can open a backing file at a time, including read-only
opens. A second open, from the same process or another process, fails with
``HRESULT_FROM_WIN32(ERROR_SHARING_VIOLATION)``. Threads in the owning
process can share the handle. The handle is released when the store closes
or the process exits. The ``LMQ_KVSTORE_USE_NTFS_STREAMS`` flag is accepted
and has no effect in the current runtime.

Compression is selected per addition. The current format can interpret some
values added with ``LMQ_COMPRESSION_NONE`` as encoded data. Consider this
limitation when storing arbitrary binary values, and verify data round trips
with the selected storage options.

See :doc:`../api/storage` for signatures, size queries, and return codes,
and :doc:`../api/compression` for the standalone compression functions.
