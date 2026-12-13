#######################################
Compressed Data and the Key-Value Store
#######################################

This tutorial builds a program in two parts:

.. tip::

   Run :ref:`the sample instructions <run-compression-storage-samples>` before working through the code.

   Start with ``CompressionRoundTrip``. It restores 4096 bytes with each format
   and compares the restored bytes with the original. Run ``KeyValueStore``
   next to check lookup and retrieval by key.

- The first part uses the compression functions of the storage component as
  a library. It compresses application buffers with a reusable workspace,
  serializes a compressed BLOB, and reads the BLOB back with the checks that
  a receiver needs.
- The second part keeps values in a persistent key-value store. It adds LZ4
  and DEFLATE entries, looks them up, retrieves and deletes them, shows the
  single-process rule, and opens the store again in read-only mode.

The snippets come from these samples of the samples repository:
``Compression\CompressionRoundTrip``, ``Compression\CompressedBlobs``,
``Storage\StoreMaintenance``, and ``Storage\KeyValueStore``. See
:doc:`samples` for the build instructions.

Read :doc:`storage` first: it describes the store, its size limit, and the
caveat for values added with ``LMQ_COMPRESSION_NONE``. The signatures,
parameters, and return codes of every function are in
:doc:`../api/compression` and :doc:`../api/storage`.

.. contents:: On this page
   :local:
   :depth: 1

Before You Start
================

Both parts use the storage header. The key generation and random data
functions come from the hashing component:

.. code:: cpp

    #include <api-lwmq-storage.h> // Compression functions and the key-value store.
    #include <api-lwmq-hash.h>    // LmqMakeRfc4122Key() and LmqMakeEntropy().

Each header links its import library: ``api-lwmq-storage-1-0.lib`` and
``api-lwmq-hash-1-0.lib``. At run time, the program needs
``api-lwmq-storage-1-0.dll`` and ``api-lwmq-hash-1-0.dll``. See
:doc:`getting-started` for the SDK include and library directories.

Every function returns an ``HRESULT``. The snippets check each result as the
samples do. ``CHECK()`` prints a failed result and exits the program.
``RETURN_IF_FAILED()`` returns a failed result from a helper function, and
``LOG_IF_FAILED()`` logs a failure during cleanup. ``SampleAllocate()`` and
``SampleFree()`` allocate and free memory on the process heap. They come from
``api-lwmq-samples-common.h`` in the samples repository, which includes the
Windows Implementation Libraries (WIL). In your own program, replace them
with your error handling and your allocator.

Compress and Restore a Buffer
=============================

.. figure:: /diagrams/guide-tutorial-compressed-storage-compress-restore.svg
   :alt: Compress and restore a buffer. Compress the input into a caller-provided encoded buffer. Use the same compression format to restore the input in a separate output buffer.
   :width: 306px
   :figclass: lwmq-diagram

The buffer functions write into buffers that you supply.
``LmqCompressBuffer()`` compresses ``Count`` bytes into an output buffer and
reports the compressed size. ``LmqDecompressBuffer()`` restores the data into
an output buffer and reports the decompressed size. Both accept
``LMQ_COMPRESSION_LZ4`` or ``LMQ_COMPRESSION_DEFLATE``.
``LMQ_COMPRESSION_DEFLATE`` produces a raw DEFLATE stream, without a zlib or
gzip header. The compression functions do not accept
``LMQ_COMPRESSION_NONE``.

``LmqCompressBuffer()`` takes an optional workspace. With a null workspace,
the function allocates and frees one for the call. For a sequence of
compressions of the same type, allocate one workspace with
``LmqAllocateCompressionWorkspace()`` and pass it to every call. The
workspace and the call must use the same compression type; a mismatch returns
``E_INVALIDARG``. A workspace serves one compression at a time: threads that
compress at the same time each need a workspace, or pass null. Free the
workspace with ``LmqFreeCompressionWorkspace()``, which sets the handle to
null. ``LmqDecompressBuffer()`` takes no workspace.

The first part of the program compresses 4,096 identical bytes with LZ4 and
with DEFLATE, restores them, and compares the result with the input. This is
the body of the ``CompressionRoundTrip`` sample:

.. code:: cpp

    BYTE Input[4096];
    BYTE Compressed[8192];
    BYTE Restored[4096];
    LMQ_COMPRESSIONTYPE Types[2] = { LMQ_COMPRESSION_LZ4, LMQ_COMPRESSION_DEFLATE };
    SIZE_T CompressedSize = 0;
    SIZE_T RestoredSize = 0;
    int Index;

    RtlFillMemory(&Input[0], sizeof(Input), 'A');

    for (Index = 0; Index < 2; Index++)
    {
        LMQ_COMPRESSIONWORKSPACE Workspace = nullptr;

        CHECK(LmqAllocateCompressionWorkspace(Types[Index], &Workspace));

        //
        // A workspace belongs to one caller. Reuse it for sequential calls.
        //

        CHECK(LmqCompressBuffer(&Input[0],
                                sizeof(Input),
                                &Compressed[0],
                                sizeof(Compressed),
                                Types[Index],
                                &CompressedSize,
                                Workspace));

        CHECK(LmqDecompressBuffer(&Compressed[0],
                                  CompressedSize,
                                  &Restored[0],
                                  sizeof(Restored),
                                  Types[Index],
                                  &RestoredSize));

        if ((RestoredSize != sizeof(Input)) ||
            (RtlCompareMemory(&Restored[0], &Input[0], sizeof(Input)) != sizeof(Input)))
        {
            PRINT_HR(E_UNEXPECTED);
            return 1;
        }

        CHECK(LmqFreeCompressionWorkspace(&Workspace));
    }

The output buffer is twice the size of the input. Data that does not
compress has a compressed form that is larger than the input.
``api-lwmq-storage.h`` documents the maximum for N bytes:

- LZ4: N + N / 255 + 16 bytes.
- DEFLATE: N + 5 bytes for each started block of 65,535 bytes.

For inputs of 16 bytes or more, a buffer of twice the input size holds the
largest output of both compressors. When the compressed data does not fit,
``LmqCompressBuffer()`` returns ``E_NOT_SUFFICIENT_BUFFER``.

When the Data Does Not Get Smaller
==================================

Random, encrypted, and already compressed data usually does not get smaller.
With an output buffer of the input size, ``E_NOT_SUFFICIENT_BUFFER`` from
``LmqCompressBuffer()`` means that the compressed form is larger than the
input. The normal response is to keep the data as it is, and to record that
it is not compressed. The ``CompressedBlobs`` sample shows this with 4,096
random bytes; here they come from ``LmqMakeEntropy()``, which fills 16 bytes
per call:

.. code:: cpp

    LMQ_ENTROPY Random[256]; // 4,096 random bytes.
    BYTE Scratch[4096];
    SIZE_T ScratchSize = 0;
    HRESULT hr;

    for (Index = 0; Index < 256; Index++)
    {
        CHECK(LmqMakeEntropy(&Random[Index]));
    }

    hr = LmqCompressBuffer(&Random[0],
                           sizeof(Random),
                           &Scratch[0],
                           sizeof(Scratch),
                           LMQ_COMPRESSION_LZ4,
                           &ScratchSize,
                           nullptr); // No workspace: the call allocates one.

    if (hr == E_NOT_SUFFICIENT_BUFFER)
    {
        //
        // The compressed form is larger than the input. Keep the data as it is.
        //
    }
    else
    {
        CHECK(hr);
    }

The bytes that ``LmqCompressBuffer()`` writes record neither the compression
type nor the original size. Keep both with the compressed data: the type
selects the decoder, and the original size is the size of the output buffer
that ``LmqDecompressBuffer()`` needs. A smaller buffer returns
``E_NOT_SUFFICIENT_BUFFER``, and a corrupted stream that announces more data
than the buffer holds fails in the same way. Data that is not a valid stream
of the selected type returns ``HRESULT_FROM_WIN32(ERROR_INVALID_DATA)``. On
success, compare ``FinalDecompressedSize`` with the original size: a
truncated stream can decompress to fewer bytes than the original data. The
sample shows the undersized buffer with half of the original size. Here,
``Compressed`` holds the DEFLATE output of the last loop iteration:

.. code:: cpp

    SIZE_T OutputSize = 0;

    hr = LmqDecompressBuffer(&Compressed[0],
                             CompressedSize,
                             &Restored[0],
                             sizeof(Restored) / 2, // Half of the original size.
                             LMQ_COMPRESSION_DEFLATE,
                             &OutputSize);

    if (hr != E_NOT_SUFFICIENT_BUFFER)
    {
        PRINT_HR(FAILED(hr) ? hr : E_UNEXPECTED);
        return 1;
    }

A BLOB That Records Its Sizes
=============================

The BLOB functions allocate the compressed representation.
``LmqCompressData()`` compresses the data into one block of memory that
holds a header and the compressed data. The header records the compression
type, the original size, and the compressed size. You can store or send the
block as it is, and restore it without other information. The optional
``CompressedDataSize`` receives the size of the block, header included.
``LmqGetCompressedDataSize()`` reads both sizes from the handle. The block
has space for the compressed form of data that does not get smaller, which
is larger than the input. Only data that does not compress, and whose size
is within a few MB of ``LMQ_MAX_COMPRESSION_DATA_SIZE``, does not fit. The
function then returns ``E_NOT_SUFFICIENT_BUFFER``. Free the block with
``LmqFreeCompressedData()``, which sets the handle to null.

The program compresses a paragraph of text, repeated four times:

.. code:: cpp

    #define PARAGRAPH "A key-value store keeps each value under a 16-byte key. " \
                      "LZ4 and DEFLATE make a text value smaller. "                \
                      "Random bytes stay as they are. "

    CHAR Text[] = PARAGRAPH PARAGRAPH PARAGRAPH PARAGRAPH;
    LMQ_COMPRESSEDDATA Blob = nullptr;
    SIZE_T BlobSize = 0;
    SIZE_T RecordedBlobSize = 0;
    SIZE_T RecordedDataSize = 0;

    CHECK(LmqCompressData(&Text[0],
                          sizeof(Text),
                          LMQ_COMPRESSION_LZ4,
                          &Blob,
                          &BlobSize));

    CHECK(LmqGetCompressedDataSize(Blob, &RecordedBlobSize, &RecordedDataSize));

    //
    // RecordedBlobSize equals BlobSize, and RecordedDataSize equals sizeof(Text).
    //

The handle is the address of the first byte of the block. To serialize the
BLOB, write ``BlobSize`` bytes from that address to a file, or copy them
into a message frame. The ``CompressedBlobs`` sample writes them to a file
with its ``WriteFileBytes()`` helper, then frees the BLOB:

.. code:: cpp

    ULONG BlobLength = 0;

    CHECK(SizeTToULong(BlobSize, &BlobLength));
    CHECK(WriteFileBytes(File, Blob, BlobLength)); // File: a handle open for writing.
    CHECK(LmqFreeCompressedData(&Blob));

Read a BLOB Back
================

The receiver holds a pointer to the bytes and knows how many bytes it
received: the size of the file, or the size of the frame.
``LmqPointerToCompressedData()`` converts the pointer to a BLOB handle. It is
an inline function of the header and does not check the data. Use the
handle only with ``LmqGetCompressedDataSize()`` and ``LmqDecompressData()``.
Release the memory with the allocator that owns it.
``LmqFreeCompressedData()`` frees only BLOBs from ``LmqCompressData()``.

The functions cannot verify the sizes recorded in a BLOB. A BLOB that
announces more bytes than you received is truncated, and decompressing it
would read beyond your buffer. Before anything else, call
``LmqGetCompressedDataSize()`` and compare the BLOB size with the number of
bytes received. A block that does not start with the header signature of a
BLOB returns ``HRESULT_FROM_WIN32(ERROR_INVALID_DATA)`` from this call.

Then get the size of the original data. ``LmqDecompressData()`` with a null
buffer and a size variable set to zero returns ``E_NOT_SUFFICIENT_BUFFER``
and the necessary size, which is the ``UncompressedDataSize`` of
``LmqGetCompressedDataSize()``. Allocate a buffer of that size, set the
variable to the buffer size, and call again. On success, the variable holds
the number of bytes written. A buffer that is smaller than the original data
returns ``E_NOT_SUFFICIENT_BUFFER`` with the necessary size. A damaged BLOB,
whose data does not decode or decodes to a size other than the recorded
size, returns ``HRESULT_FROM_WIN32(ERROR_INVALID_DATA)``.

.. code:: cpp

    HRESULT
    DecompressReceivedBlob (
        PCVOID Received,
        SIZE_T ReceivedSize,
        PVOID* Data,
        PSIZE_T DataSize
        )
    {
        const LMQ_COMPRESSEDDATA Blob = LmqPointerToCompressedData(Received);
        SIZE_T BlobSize = 0;
        SIZE_T OriginalSize = 0;
        SIZE_T Count = 0;
        PVOID Buffer = nullptr;
        HRESULT hr;

        *Data = nullptr;
        *DataSize = 0;

        //
        // Reject a truncated BLOB before any decompression.
        //

        RETURN_IF_FAILED(LmqGetCompressedDataSize(Blob, &BlobSize, &OriginalSize));

        if (BlobSize > ReceivedSize)
        {
            return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
        }

        //
        // Size query: a null buffer and a size of zero. Count receives
        // OriginalSize.
        //

        hr = LmqDecompressData(Blob, nullptr, &Count);

        if (hr != E_NOT_SUFFICIENT_BUFFER)
        {
            return FAILED(hr) ? hr : E_UNEXPECTED;
        }

        RETURN_IF_FAILED(SampleAllocate(Count, &Buffer));

        hr = LmqDecompressData(Blob, Buffer, &Count);

        if (FAILED(hr))
        {
            LOG_IF_FAILED(SampleFree(&Buffer));

            return hr;
        }

        *Data = Buffer;
        *DataSize = Count;

        return S_OK;
    }

The sample calls this function twice: with the bytes read from the file, and
with the same bytes and a ``ReceivedSize`` one byte smaller. The second call
fails with ``ERROR_INVALID_DATA`` from the size comparison, before any
decompression. These checks reject truncation and data that does not decode.
To detect deliberate changes, add an HMAC as described in
:doc:`supporting-features`.

Open a Store
============

The second part of the program keeps values in a persistent key-value store.
``LmqOpenKvStore()`` opens the store, or creates the backing file if it does
not exist. The ``StoreMaintenance`` sample opens its store with the
sparse-file flag and a maximum size of 1 GB:

.. code:: cpp

    LMQ_KVSTORE Store = nullptr;

    CHECK(LmqOpenKvStore(L"C:\\ProgramData\\Contoso\\catalog.db",
                         LMQ_KVSTORE_USE_NTFS_SPARSE_FILE,
                         LMQ_KVSTORE_1GB_MAX_SIZE,
                         FALSE, // Read and write.
                         &Store));

``MaximumSizeBytes`` is the maximum size of the memory map of the store, and
the limit of the backing file. The store rounds it up to a multiple of the
page size. The minimum is two pages. The ``LMQ_KVSTORE_1MB_MAX_SIZE`` to
``LMQ_KVSTORE_64GB_MAX_SIZE`` macros give powers of two. The store allocates
disk space as entries are written. The backing file grows as entries are
written,
with or without the sparse-file flag. Select a maximum with space for the
data of the store. When an entry does not fit in the memory map,
``LmqAddKvStoreEntry()`` returns an error. When the sample closes its store,
it prints the size of the backing file, the size allocated on disk, and
whether the sparse attribute is set. The file is much smaller than the 1 GB
maximum.

``LMQ_KVSTORE_USE_NTFS_SPARSE_FILE`` marks the backing file as an NTFS sparse
file. The flag needs a volume that supports sparse files, such as NTFS or
ReFS; on another volume, the open fails. The sample checks the volume first
with ``GetVolumeInformationW()`` and ``FILE_SUPPORTS_SPARSE_FILES``, and
prints an error that names the fix. The flag has no effect on a read-only
open. ``LMQ_KVSTORE_NORMAL`` selects no flag, and
``LMQ_KVSTORE_USE_NTFS_STREAMS`` is accepted and has no effect.

Add Entries with LZ4 and DEFLATE
================================

Keys are 128-bit ``LMQ_KEY`` values. ``LmqMakeRfc4122Key()`` creates a
random key. The application keeps the keys it used: the API has no function
that enumerates them. The key derivation functions and their collision
considerations in :doc:`caching` apply to the store as well; see
:doc:`../api/hashing` for the functions.

``LmqAddKvStoreEntry()`` selects the compression for each entry:
``LMQ_COMPRESSION_LZ4``, ``LMQ_COMPRESSION_DEFLATE``, or
``LMQ_COMPRESSION_NONE``. A new entry replaces the entry with the same key.
The compressed form can be equal to or larger than the data, for random or
already compressed data and for tiny values. The store then keeps the
original data, flagged as uncompressed, and ``LmqRetrieveKvStoreEntry()``
returns it as it is. In both cases, the size reported for the entry is the
size of the original data. With compression, a value can have up to
``LMQ_MAX_COMPRESSION_DATA_SIZE`` bytes. Without compression, it can have
up to ``ULONG_MAX`` bytes, subject to the capacity of the store. A larger
value returns ``E_INVALIDARG`` and stores nothing. An empty value is stored
without compression.

The program adds the text with DEFLATE and the random bytes with LZ4:

.. code:: cpp

    LMQ_KEY TextKey;
    LMQ_KEY RandomKey;

    CHECK(LmqMakeRfc4122Key(&TextKey));
    CHECK(LmqMakeRfc4122Key(&RandomKey));

    CHECK(LmqAddKvStoreEntry(Store,
                             &TextKey,
                             &Text[0],
                             sizeof(Text),
                             LMQ_COMPRESSION_DEFLATE));

    CHECK(LmqAddKvStoreEntry(Store,
                             &RandomKey,
                             &Random[0],
                             sizeof(Random),
                             LMQ_COMPRESSION_LZ4));

The sample adds the text and the random bytes with both compression types.
It compresses each value a second time with ``LmqCompressBuffer()`` to show
the outcome:

- The output for the text is smaller than the text, and the entry is stored
  compressed.
- The output for the random bytes is larger, and the entry keeps the
  original bytes.

One Process at a Time
=====================

A store holds its backing file from the open until ``LmqCloseKvStore()`` or
the end of the process. A second ``LmqOpenKvStore()`` of the same file, from
the same process or from another process, read-only or not, fails at once
with ``HRESULT_FROM_WIN32(ERROR_SHARING_VIOLATION)``. The open does not wait
for the first store to close, and the store keeps no lock file. The sample
shows this with a second, read-only open when the first store is open:

.. code:: cpp

    LMQ_KVSTORE Second = nullptr;

    hr = LmqOpenKvStore(L"C:\\ProgramData\\Contoso\\catalog.db",
                        LMQ_KVSTORE_USE_NTFS_SPARSE_FILE,
                        LMQ_KVSTORE_1GB_MAX_SIZE,
                        TRUE, // Read-only.
                        &Second);

    if (hr != HRESULT_FROM_WIN32(ERROR_SHARING_VIOLATION))
    {
        PRINT_HR(FAILED(hr) ? hr : E_UNEXPECTED);
        return 1;
    }

Several threads of the owning process can share the handle. When several
processes need the data, put the store under one owning process and let the
others reach it through a channel, as in :ref:`scenario-local-data-service`.

Look Up, Retrieve, and Delete
=============================

``LmqLookupKvStoreEntry()`` tests for an entry and reports the size of its
original data. A missing key returns ``HRESULT_FROM_WIN32(ERROR_NOT_FOUND)``
and a size of zero; the size pointer is optional.

``LmqRetrieveKvStoreEntry()`` copies the original data of an entry and
decompresses compressed entries. Its size variable holds the buffer size on
input, and the number of bytes written on output. That number can be less
than the buffer size. Set the variable to the buffer size again before the
next call. With a null buffer and a size of zero, the function returns
``E_NOT_SUFFICIENT_BUFFER`` and the necessary size, and writes nothing. A
buffer that is too small gets the same result. A size query for an empty
entry returns ``S_OK`` and a size of zero. A damaged entry returns
``HRESULT_FROM_WIN32(ERROR_INVALID_DATA)``. The helper function of the
program looks up an entry, asks for its size, and retrieves it into a
buffer of that size:

.. code:: cpp

    HRESULT
    RetrieveEntry (
        LMQ_KVSTORE Store,
        PCLMQ_KEY Key,
        PVOID* Data,
        PSIZE_T DataSize
        )
    {
        SIZE_T Found = 0;
        SIZE_T Size = 0;
        PVOID Buffer = nullptr;
        HRESULT hr;

        *Data = nullptr;
        *DataSize = 0;

        RETURN_IF_FAILED(LmqLookupKvStoreEntry(Store, Key, &Found));

        //
        // Size query: a null buffer and a size of zero. Size receives the
        // size of the original data, the same value as Found. An empty
        // entry returns S_OK and a size of zero: there is nothing to copy.
        //

        hr = LmqRetrieveKvStoreEntry(Store, Key, nullptr, &Size);

        if (SUCCEEDED(hr))
        {
            return S_OK;
        }

        if (hr != E_NOT_SUFFICIENT_BUFFER)
        {
            return hr;
        }

        RETURN_IF_FAILED(SampleAllocate(Size, &Buffer));

        hr = LmqRetrieveKvStoreEntry(Store, Key, Buffer, &Size);

        if (FAILED(hr))
        {
            LOG_IF_FAILED(SampleFree(&Buffer));

            return hr;
        }

        *Data = Buffer;
        *DataSize = Size;

        return S_OK;
    }

``LmqDeleteKvStoreEntry()`` removes an entry. It returns ``S_OK`` also when
the store has no entry with the key. The program retrieves the text,
deletes it, and confirms that it is gone. Then it closes the store with
``LmqCloseKvStore()``, which releases the backing file and sets the handle
to null. Make sure that no other thread uses the store during and after the
close:

.. code:: cpp

    PVOID Data = nullptr;
    SIZE_T DataSize = 0;

    CHECK(RetrieveEntry(Store, &TextKey, &Data, &DataSize));

    //
    // DataSize equals sizeof(Text), and Data holds the text.
    //

    CHECK(SampleFree(&Data));
    CHECK(LmqDeleteKvStoreEntry(Store, &TextKey));

    if (LmqLookupKvStoreEntry(Store, &TextKey, nullptr) != HRESULT_FROM_WIN32(ERROR_NOT_FOUND))
    {
        PRINT_HR(E_UNEXPECTED);
        return 1;
    }

    //
    // A second delete of the same key returns S_OK.
    //

    CHECK(LmqDeleteKvStoreEntry(Store, &TextKey));
    CHECK(LmqCloseKvStore(&Store));

Reopen in Read-Only Mode
========================

``ReadOnly`` set to ``TRUE`` opens an existing store for reading. The
backing file must exist. A read-only open of a missing file returns
``HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND)`` and does not create the file.
Set ``MaximumSizeBytes`` to a positive value. A read-only open ignores it. The
sparse-file flag has no effect. ``LmqAddKvStoreEntry()`` and
``LmqDeleteKvStoreEntry()`` return ``E_ACCESSDENIED`` on a read-only store.
The ``KeyValueStore`` sample stores one value with LZ4 selected, and closes
the store. It opens the store again read-only, and retrieves the value into
a buffer of the original size:

.. code:: cpp

    LMQ_KEY Key;
    CHAR Value[] = "A persistent LwMQ value.";
    CHAR Retrieved[sizeof(Value)];
    SIZE_T Size = sizeof(Retrieved);

    CHECK(LmqMakeRfc4122Key(&Key));

    CHECK(LmqOpenKvStore(L"C:\\ProgramData\\Contoso\\settings.db",
                         LMQ_KVSTORE_NORMAL,
                         LMQ_KVSTORE_1MB_MAX_SIZE,
                         FALSE,
                         &Store));

    CHECK(LmqAddKvStoreEntry(Store,
                             &Key,
                             &Value[0],
                             sizeof(Value),
                             LMQ_COMPRESSION_LZ4));

    CHECK(LmqCloseKvStore(&Store));

    //
    // The value survives the close. Reopen the store for read access.
    //

    CHECK(LmqOpenKvStore(L"C:\\ProgramData\\Contoso\\settings.db",
                         LMQ_KVSTORE_NORMAL,
                         LMQ_KVSTORE_1MB_MAX_SIZE,
                         TRUE,
                         &Store));

    CHECK(LmqRetrieveKvStoreEntry(Store, &Key, &Retrieved[0], &Size));

    //
    // Size equals sizeof(Value), and Retrieved holds the value.
    //

    CHECK(LmqCloseKvStore(&Store));

.. _run-compression-storage-samples:

Run the Samples
===============

The four samples verify their results and return a nonzero exit code on
failure. None of them needs elevation.

- ``CompressionRoundTrip`` takes no arguments.
- ``CompressedBlobs [-deflate] [-file <file>]`` uses LZ4 by default and
  DEFLATE with ``-deflate``. The BLOB goes to a temporary file that the
  sample deletes, or to the file given with ``-file``, which it keeps.
- ``StoreMaintenance [-path <file>] [-keep]`` uses a backing file in the
  temporary folder, or the file given with ``-path``. It deletes the
  temporary file unless ``-keep`` is given, and keeps a file given with
  ``-path``. The file must be on a volume that supports sparse files.
- ``KeyValueStore`` takes no arguments and deletes its temporary backing
  file.

Where to Go Next
================

- :doc:`storage` and :doc:`../api/storage` for the store, and
  :doc:`../api/compression` for the compression functions.
- :doc:`caching` for the in-memory caches, which use the same 128-bit keys
  and have compression options of their own.
- :doc:`supporting-features` for checksums and HMACs that protect stored or
  transmitted data.

.. seealso::

   * :doc:`tutorial-secure-cache`
     for keeping compressed values in a bounded in-memory cache.
