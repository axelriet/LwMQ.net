****************
LwMQ Storage API
****************

The storage API manages on-disk key-value stores. The component also
provides :doc:`compression` functions for use with stored values or
application buffers.

The storage component includes LMDB, licensed under the
`OpenLDAP Public License`_.

``LMQ_KVSTORE_USE_NTFS_STREAMS`` is accepted and has no effect.

.. _OpenLDAP Public License: https://github.com/LMDB/lmdb/blob/mdb.master/libraries/liblmdb/LICENSE

Header File
===========

.. code:: cpp

    #include <api-lwmq-storage.h>

Binaries
========

.. code:: cpp

    api-lwmq-storage-1-0.dll

Dependencies
============

.. code:: cpp

    api-lwmq-hash-1-0.dll

Overview
========

Types
-----

.. code:: cpp

    LMQ_KVSTORE

Key-Value Storage Functions
---------------------------

.. code:: cpp

    LMQAPI
    LmqOpenKvStore (
        PCWSTR Pathname,
        UINT32 CreationFlags,
        SIZE_T MaximumSizeBytes,
        BOOL ReadOnly,
        PLMQ_KVSTORE KvStore
        );

    LMQAPI
    LmqAddKvStoreEntry (
        LMQ_KVSTORE KvStore,
        PCLMQ_KEY Key,
        PVOID Data,
        SIZE_T DataSize,
        LMQ_COMPRESSIONTYPE CompressionType
        );

    LMQAPI
    LmqLookupKvStoreEntry (
        LMQ_KVSTORE KvStore,
        PCLMQ_KEY Key,
        PSIZE_T DataSize
    );

    LMQAPI
    LmqRetrieveKvStoreEntry (
        LMQ_KVSTORE KvStore,
        PCLMQ_KEY Key,
        PVOID Data,
        PSIZE_T DataSize
        );

    LMQAPI
    LmqDeleteKvStoreEntry (
        LMQ_KVSTORE KvStore,
        PCLMQ_KEY Key
        );

    LMQAPI
    LmqCloseKvStore (
        PLMQ_KVSTORE KvStore
        );


Compression of Entries
----------------------

``LmqAddKvStoreEntry()`` accepts ``LMQ_COMPRESSION_LZ4``,
``LMQ_COMPRESSION_DEFLATE``, or ``LMQ_COMPRESSION_NONE``.
``LmqLookupKvStoreEntry()`` reports the original value size, and
``LmqRetrieveKvStoreEntry()`` returns the original value.

.. important::

    With ``LMQ_COMPRESSION_NONE``, certain byte patterns can be interpreted
    as compressed values. For arbitrary binary values, select a compression
    mode that encodes the value with its storage header. See :doc:`../guide/storage`.

With compression enabled, values must not exceed
``LMQ_MAX_COMPRESSION_DATA_SIZE``. With compression disabled, the API accepts
sizes up to ``ULONG_MAX``, subject to the store's capacity and available memory.

Return Codes
------------

``LmqRetrieveKvStoreEntry()`` returns ``E_NOT_SUFFICIENT_BUFFER`` when the
supplied buffer is too small. It also returns it when you call it with a null
buffer and a size of zero, to get the necessary size. In both cases, the size
variable receives the necessary buffer size, and the function writes nothing
to the buffer.

For a missing entry, ``LmqLookupKvStoreEntry()`` and
``LmqRetrieveKvStoreEntry()`` return ``HRESULT_FROM_WIN32(ERROR_NOT_FOUND)``.
``LmqDeleteKvStoreEntry()`` returns ``S_OK``.

Concurrency
-----------

Several threads in one process can share an open key-value store handle.
Coordinate closing the handle with all users of it.

Open each backing file only once, in one process at a time.

Constants
=========

.. code:: cpp

    //
    // Creation flags.
    //

    #define LMQ_KVSTORE_NORMAL                  0x00000000
    #define LMQ_KVSTORE_USE_NTFS_STREAMS        0x00000001
    #define LMQ_KVSTORE_USE_NTFS_SPARSE_FILE    0x00000002

    //
    // Size macros for MaximumSizeBytes.
    //

    #define LMQ_KVSTORE_1MB_MAX_SIZE            (1024 * 1024ULL)
    #define LMQ_KVSTORE_2MB_MAX_SIZE            (2 * LMQ_KVSTORE_1MB_MAX_SIZE)

    // ... powers of two up to:

    #define LMQ_KVSTORE_64GB_MAX_SIZE           (65536 * LMQ_KVSTORE_1MB_MAX_SIZE)

The ``LMQ_COMPRESSIONTYPE`` values and ``LMQ_MAX_COMPRESSION_DATA_SIZE`` are
described in :doc:`compression`.

Types
=====

.. c:type:: LMQ_KVSTORE

    An opaque key-value store handle. Pass only handles returned by
    LmqOpenKvStore(). An invalid handle can terminate the calling process.

Functions
=========

.. c:function:: LMQAPI LmqOpenKvStore(PCWSTR Pathname, UINT32 CreationFlags, SIZE_T MaximumSizeBytes, BOOL ReadOnly, PLMQ_KVSTORE KvStore)

    Opens a key-value store, or creates it if the backing file does not
    exist.

    :param Pathname: The full path of the backing file. An empty path returns E_INVALIDARG.

    :param CreationFlags: LMQ_KVSTORE_NORMAL, or a combination of LMQ_KVSTORE_USE_NTFS_SPARSE_FILE and LMQ_KVSTORE_USE_NTFS_STREAMS. LMQ_KVSTORE_USE_NTFS_SPARSE_FILE marks the backing file as an NTFS sparse file. LMQ_KVSTORE_USE_NTFS_STREAMS has no effect. Other flags return E_INVALIDARG.

    :param MaximumSizeBytes: The maximum size of the memory map of the store, which is the maximum size of the backing file. The value must not be zero. The store rounds it up to a multiple of the page size. The minimum size is two pages. A read-only open ignores this value and maps the existing file.

    :param ReadOnly: TRUE to open an existing store in read-only mode. If the backing file does not exist, a read-only open returns HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) and does not create the file.

    :param KvStore: A pointer to a variable that receives the store handle. On failure, the variable receives null. Close the store with LmqCloseKvStore().

    The function returns these values:

    - S_OK on success.
    - E_INVALIDARG for an incorrect parameter.
    - HRESULT_FROM_WIN32(ERROR_SHARING_VIOLATION) at once if the backing file is already open as a store, in this process or in another process.
    - An HRESULT_FROM_WIN32 value for an operating system error.

    .. note:: The store does not reserve MaximumSizeBytes on disk. The backing file grows as entries are written, with or without LMQ_KVSTORE_USE_NTFS_SPARSE_FILE. A store keeps no lock file and holds its backing file until it is closed or the process ends. Threads of the owning process can share the handle.

.. code:: cpp

    LMQ_KVSTORE KvStore;

    HRESULT hr = LmqOpenKvStore(L"C:\\ProgramData\\Contoso\\orders.db",
                                LMQ_KVSTORE_NORMAL,
                                LMQ_KVSTORE_1GB_MAX_SIZE,
                                FALSE, // Read and write.
                                &KvStore);

.. c:function:: LMQAPI LmqAddKvStoreEntry(LMQ_KVSTORE KvStore, PCLMQ_KEY Key, PVOID Data, SIZE_T DataSize, LMQ_COMPRESSIONTYPE CompressionType)

    Adds an entry to a key-value store. The new entry replaces an entry with
    the same key.

    :param KvStore: The store to add the entry to.

    :param Key: A pointer to the 16-byte key of the entry. A null pointer returns E_INVALIDARG.

    :param Data: A pointer to the data of the entry. A null pointer with a nonzero DataSize returns E_INVALIDARG.

    :param DataSize: The size of the data in bytes. Without compression, the maximum is ULONG_MAX. With compression, the maximum is LMQ_MAX_COMPRESSION_DATA_SIZE. A larger size returns E_INVALIDARG, and the function stores nothing. An entry with a DataSize of zero is stored without compression.

    :param CompressionType: LMQ_COMPRESSION_NONE, LMQ_COMPRESSION_LZ4, or LMQ_COMPRESSION_DEFLATE. LMQ_COMPRESSION_DEFLATE stores a raw DEFLATE stream, without a zlib or gzip header. Another value returns E_INVALIDARG. If compression does not make the data smaller, the function stores the original data.

    The function returns S_OK on success. A write to a store opened in read-only mode returns E_ACCESSDENIED. A store without space for the entry in its memory map returns an error. Errors of the operating system are returned as HRESULT_FROM_WIN32 values.

.. code:: cpp

    HRESULT hr = LmqAddKvStoreEntry(KvStore,
                                    &Key,
                                    Order,
                                    OrderSizeBytes,
                                    LMQ_COMPRESSION_LZ4);

.. c:function:: LMQAPI LmqLookupKvStoreEntry(LMQ_KVSTORE KvStore, PCLMQ_KEY Key, PSIZE_T DataSize)

    Finds an entry and gets the buffer size necessary to retrieve it.

    :param KvStore: The store to search.

    :param Key: A pointer to the 16-byte key of the entry.

    :param DataSize: An optional pointer to a variable that receives the size of the original data of the entry.

    The function returns S_OK if it found the entry, and HRESULT_FROM_WIN32(ERROR_NOT_FOUND) if it did not.

.. code:: cpp

    SIZE_T DataSize;

    HRESULT hr = LmqLookupKvStoreEntry(KvStore,
                                       &Key,
                                       &DataSize);

.. c:function:: LMQAPI LmqRetrieveKvStoreEntry(LMQ_KVSTORE KvStore, PCLMQ_KEY Key, PVOID Data, PSIZE_T DataSize)

    Copies the original data of an entry. The function decompresses
    compressed entries.

    :param KvStore: The store to search.

    :param Key: A pointer to the 16-byte key of the entry.

    :param Data: A pointer to the buffer that receives the data, or null to get the necessary size.

    :param DataSize: A pointer to a variable. On input, it holds the size of the buffer in bytes. On output, it holds the number of bytes written, which can be less than the buffer size. Set it again to the buffer size before the next call. To get the necessary size, pass a null Data pointer and set the variable to zero.

    The function returns these values:

    - S_OK on success. A size query for an empty entry also returns S_OK, with a size of zero.
    - HRESULT_FROM_WIN32(ERROR_NOT_FOUND) if the store does not have the key.
    - E_NOT_SUFFICIENT_BUFFER for a buffer that is too small, and for a size query. The variable receives the necessary size. The function writes nothing to the buffer.
    - E_INVALIDARG for a non-null Data pointer with a null DataSize pointer, and for a null Data pointer with a nonzero size.
    - HRESULT_FROM_WIN32(ERROR_INVALID_DATA) for a damaged entry.

.. code:: cpp

    SIZE_T DataSize = 0;

    HRESULT hr = LmqRetrieveKvStoreEntry(KvStore,
                                         &Key,
                                         nullptr, // Get the necessary size.
                                         &DataSize);

    if (hr == E_NOT_SUFFICIENT_BUFFER)
    {
        //
        // Allocate DataSize bytes, then call again with the buffer.
        //
    }

.. c:function:: LMQAPI LmqDeleteKvStoreEntry(LMQ_KVSTORE KvStore, PCLMQ_KEY Key)

    Removes an entry from a key-value store.

    :param KvStore: The store to remove the entry from.

    :param Key: A pointer to the 16-byte key of the entry.

    The function returns S_OK on success, also when the store does not have the key. A delete in a store opened in read-only mode returns E_ACCESSDENIED.

.. code:: cpp

    HRESULT hr = LmqDeleteKvStoreEntry(KvStore,
                                       &Key);

.. c:function:: LMQAPI LmqCloseKvStore(PLMQ_KVSTORE KvStore)

    Closes a key-value store and releases its backing file.

    :param KvStore: A pointer to the store handle. On success, the function sets the handle to null.

    .. note:: Make sure that no other thread uses the store during and after the call.

.. code:: cpp

    HRESULT hr = LmqCloseKvStore(&KvStore);

.. seealso::

   * :doc:`../guide/tutorial-compressed-storage`
     for opening a store, writing records, and reading them back.
   * :doc:`common-types` for the key type used in storage and caching.
