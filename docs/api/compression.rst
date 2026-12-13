********************
LwMQ Compression API
********************

The compression API provides LZ4 and Deflate functions for application
buffers. Compression size and CPU use depend on the method and input.
Random, encrypted, or already compressed data might not become smaller.

The API has two modes:

- The BLOB functions allocate a compressed representation, which the caller
  releases with ``LmqFreeCompressedData()``.
- The buffer functions write into caller-supplied buffers.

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

    LMQ_COMPRESSIONTYPE
    LMQ_COMPRESSIONWORKSPACE
    LMQ_COMPRESSEDDATA

Buffer Compression Functions
----------------------------

.. code:: cpp

    LMQAPI
    LmqAllocateCompressionWorkspace (
        LMQ_COMPRESSIONTYPE CompressionType,
        PLMQ_COMPRESSIONWORKSPACE CompressionWorkspace
        );

    LMQAPI
    LmqFreeCompressionWorkspace (
        PLMQ_COMPRESSIONWORKSPACE CompressionWorkspace
        );

    LMQAPI
    LmqCompressBuffer (
        PCVOID Bytes,
        SIZE_T Count,
        PVOID CompressedBuffer,
        SIZE_T CompressedBufferSize,
        LMQ_COMPRESSIONTYPE CompressionType,
        PSIZE_T FinalCompressedSize,
        LMQ_COMPRESSIONWORKSPACE CompressionWorkspace // Optional
        );

    LMQAPI
    LmqDecompressBuffer (
        PCVOID CompressedBuffer,
        SIZE_T CompressedBufferSize,
        PVOID Bytes,
        SIZE_T Count,
        LMQ_COMPRESSIONTYPE CompressionType,
        PSIZE_T FinalDecompressedSize // Optional
        );

One-Shot Compression Functions (BLOB)
-------------------------------------

.. code:: cpp

    LMQAPI
    LmqCompressData (
        PCVOID Bytes,
        SIZE_T Count,
        LMQ_COMPRESSIONTYPE CompressionType,
        PLMQ_COMPRESSEDDATA CompressedData,
        PSIZE_T CompressedDataSize
        );

    LMQAPI
    LmqDecompressData (
        const LMQ_COMPRESSEDDATA CompressedData,
        PVOID Bytes,
        PSIZE_T Count
        );

    LMQAPI
    LmqGetCompressedDataSize (
        const LMQ_COMPRESSEDDATA CompressedData,
        PSIZE_T CompressedBlobSize,
        PSIZE_T UncompressedDataSize
        );

    LMQAPI
    LmqFreeCompressedData (
        PLMQ_COMPRESSEDDATA CompressedData
        );

    const
    LMQ_COMPRESSEDDATA
    LmqPointerToCompressedData (
        PCVOID Pointer
        );

Return Codes
------------

The following functions report insufficient buffer capacity with
``E_NOT_SUFFICIENT_BUFFER``:

* ``LmqCompressBuffer()``: the compressed data does not fit in the supplied
  buffer. This is normal with data that does not compress: its compressed
  form is larger than the original.

* ``LmqDecompressBuffer()``: the decompressed data does not fit in the
  supplied buffer. A corrupted stream that announces more data than the
  buffer can hold fails in the same way.

* ``LmqDecompressData()``: the buffer is null, or smaller than the original
  data. The size variable receives the needed buffer size.

.. note::

    ``E_NOT_SUFFICIENT_BUFFER`` is defined as
    ``HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER)``.

Constants
=========

.. code:: cpp

    #define LMQ_MAX_COMPRESSION_DATA_SIZE      0x7F000000

    typedef enum : DWORD // DWORD values in C.
    {
        LMQ_COMPRESSION_NONE,
        LMQ_COMPRESSION_LZ4,
        LMQ_COMPRESSION_DEFLATE
    }
    LMQ_COMPRESSIONTYPE;

``LMQ_MAX_COMPRESSION_DATA_SIZE`` is the largest data size that the
functions compress or decompress: 2,130,706,432 bytes (2,032 MB). It is
also the largest size of a compressed data buffer. Every function returns
``E_INVALIDARG`` for a larger size argument. A BLOB whose header holds a
size of zero or a larger size returns
``HRESULT_FROM_WIN32(ERROR_INVALID_DATA)``.

``LMQ_COMPRESSION_LZ4`` selects LZ4 compression. ``LMQ_COMPRESSION_DEFLATE``
selects DEFLATE compression and produces a raw DEFLATE stream, without a zlib
or gzip header. The compression functions do not accept
``LMQ_COMPRESSION_NONE``.

Types
=====

.. c:type:: LMQ_COMPRESSIONWORKSPACE

    An opaque compression workspace handle, from
    LmqAllocateCompressionWorkspace().

.. c:type:: LMQ_COMPRESSEDDATA

    An opaque handle of a compressed data BLOB. The BLOB is one block of
    memory that holds a header and the compressed data.

Functions
=========

.. c:function:: LMQAPI LmqAllocateCompressionWorkspace(LMQ_COMPRESSIONTYPE CompressionType, PLMQ_COMPRESSIONWORKSPACE CompressionWorkspace)

    Allocates a workspace for LmqCompressBuffer(). Reuse one workspace for
    sequential compressions of the same type.

    :param CompressionType: LMQ_COMPRESSION_LZ4 or LMQ_COMPRESSION_DEFLATE. Another value returns E_INVALIDARG.

    :param CompressionWorkspace: A pointer to a variable that receives the workspace handle. Free the workspace with LmqFreeCompressionWorkspace().

    The function returns S_OK on success, E_INVALIDARG for an invalid compression type, or an out-of-memory error.

    .. note:: A workspace serves one compression at a time. Threads that compress at the same time each need a workspace.

.. code:: cpp

    LMQ_COMPRESSIONWORKSPACE Workspace;

    HRESULT hr = LmqAllocateCompressionWorkspace(LMQ_COMPRESSION_LZ4,
                                                 &Workspace);

.. c:function:: LMQAPI LmqFreeCompressionWorkspace(PLMQ_COMPRESSIONWORKSPACE CompressionWorkspace)

    Frees a compression workspace. The function erases the workspace before it
    frees it.

    :param CompressionWorkspace: A pointer to the workspace handle. The function sets the handle to null.

.. code:: cpp

    HRESULT hr = LmqFreeCompressionWorkspace(&Workspace);

.. c:function:: LMQAPI LmqCompressBuffer(PCVOID Bytes, SIZE_T Count, PVOID CompressedBuffer, SIZE_T CompressedBufferSize, LMQ_COMPRESSIONTYPE CompressionType, PSIZE_T FinalCompressedSize, LMQ_COMPRESSIONWORKSPACE CompressionWorkspace)

    Compresses data into a caller-supplied buffer.

    :param Bytes: A pointer to the data to compress.

    :param Count: The size of the data in bytes, from 1 to LMQ_MAX_COMPRESSION_DATA_SIZE.

    :param CompressedBuffer: A pointer to the buffer that receives the compressed data.

    :param CompressedBufferSize: The size of the output buffer in bytes, from 1 to LMQ_MAX_COMPRESSION_DATA_SIZE.

    :param CompressionType: LMQ_COMPRESSION_LZ4 or LMQ_COMPRESSION_DEFLATE.

    :param FinalCompressedSize: A pointer to a variable that receives the size of the compressed data in bytes.

    :param CompressionWorkspace: An optional workspace of the same compression type. If null, the function allocates and frees a workspace for the call.

    The function returns these values:

    - S_OK on success.
    - E_NOT_SUFFICIENT_BUFFER if the compressed data does not fit in the output buffer. This is normal for data that does not compress.
    - E_INVALIDARG for a Count or CompressedBufferSize of zero or larger than LMQ_MAX_COMPRESSION_DATA_SIZE.
    - E_INVALIDARG for an unknown compression type, or for a workspace of the other compression type.

.. code:: cpp

    SIZE_T CompressedSize;

    HRESULT hr = LmqCompressBuffer(Data,
                                   DataSize,
                                   CompressedBuffer,
                                   CompressedBufferSize,
                                   LMQ_COMPRESSION_LZ4,
                                   &CompressedSize,
                                   Workspace); // Or nullptr.

.. c:function:: LMQAPI LmqDecompressBuffer(PCVOID CompressedBuffer, SIZE_T CompressedBufferSize, PVOID Bytes, SIZE_T Count, LMQ_COMPRESSIONTYPE CompressionType, PSIZE_T FinalDecompressedSize)

    Decompresses data into a caller-supplied buffer.

    :param CompressedBuffer: A pointer to the compressed data.

    :param CompressedBufferSize: The size of the compressed data in bytes, at most LMQ_MAX_COMPRESSION_DATA_SIZE.

    :param Bytes: A pointer to the buffer that receives the decompressed data.

    :param Count: The size of the output buffer in bytes, at most LMQ_MAX_COMPRESSION_DATA_SIZE.

    :param CompressionType: The compression type that compressed the data: LMQ_COMPRESSION_LZ4 or LMQ_COMPRESSION_DEFLATE.

    :param FinalDecompressedSize: An optional pointer to a variable that receives the size of the decompressed data in bytes.

    The function returns these values:

    - S_OK on success.
    - E_NOT_SUFFICIENT_BUFFER if the decompressed data does not fit in the output buffer.
    - E_INVALIDARG for a size larger than LMQ_MAX_COMPRESSION_DATA_SIZE or an unknown compression type.
    - An error for data that is not a correct stream of the selected type.

    .. note:: The compressed data does not record its original size. Keep the original size with the compressed data, and compare it with FinalDecompressedSize. A truncated stream can decompress to fewer bytes than the original data.

.. code:: cpp

    SIZE_T DecompressedSize;

    HRESULT hr = LmqDecompressBuffer(CompressedBuffer,
                                     CompressedSize,
                                     Data,
                                     OriginalSize,
                                     LMQ_COMPRESSION_LZ4,
                                     &DecompressedSize);

.. c:function:: LMQAPI LmqCompressData(PCVOID Bytes, SIZE_T Count, LMQ_COMPRESSIONTYPE CompressionType, PLMQ_COMPRESSEDDATA CompressedData, PSIZE_T CompressedDataSize)

    Compresses data into a BLOB that the function allocates. The BLOB
    records the compression type, the original size, and the compressed
    size.

    :param Bytes: A pointer to the data to compress.

    :param Count: The size of the data in bytes, from 1 to LMQ_MAX_COMPRESSION_DATA_SIZE.

    :param CompressionType: LMQ_COMPRESSION_LZ4 or LMQ_COMPRESSION_DEFLATE.

    :param CompressedData: A pointer to a variable that receives the BLOB handle. Free the BLOB with LmqFreeCompressedData().

    :param CompressedDataSize: An optional pointer to a variable that receives the size of the BLOB in bytes, header included.

    The function returns S_OK on success, E_INVALIDARG for an invalid size or compression type, or an out-of-memory error.

    .. note:: The function allocates the worst-case output size of the compressor, up to LMQ_MAX_COMPRESSION_DATA_SIZE. Data that does not compress can be too large for that output. This occurs when its size is within a few MB of LMQ_MAX_COMPRESSION_DATA_SIZE. The function then returns E_NOT_SUFFICIENT_BUFFER.

.. code:: cpp

    LMQ_COMPRESSEDDATA Blob;
    SIZE_T BlobSize;

    HRESULT hr = LmqCompressData(Data,
                                 DataSize,
                                 LMQ_COMPRESSION_DEFLATE,
                                 &Blob,
                                 &BlobSize);

.. c:function:: LMQAPI LmqDecompressData(const LMQ_COMPRESSEDDATA CompressedData, PVOID Bytes, PSIZE_T Count)

    Decompresses a BLOB into a caller-supplied buffer.

    :param CompressedData: The BLOB handle, from LmqCompressData() or LmqPointerToCompressedData().

    :param Bytes: A pointer to the buffer that receives the decompressed data, or null to get the necessary size.

    :param Count: A pointer to a variable. On input, it holds the size of the buffer in bytes. On output, it holds the number of bytes written. To get the necessary size, pass a null Bytes pointer and set the variable to zero.

    The function returns S_OK on success. It returns E_NOT_SUFFICIENT_BUFFER if the buffer is null or smaller than the original data; the variable then receives the necessary size. A null Bytes pointer with a nonzero size returns E_INVALIDARG. A null handle, a handle whose BLOB header cannot be read, a BLOB with an incorrect header signature, a BLOB whose header holds a size of zero or a size larger than LMQ_MAX_COMPRESSION_DATA_SIZE, and a damaged BLOB return HRESULT_FROM_WIN32(ERROR_INVALID_DATA).

.. code:: cpp

    SIZE_T Count = 0;

    HRESULT hr = LmqDecompressData(Blob,
                                   nullptr, // Get the necessary size.
                                   &Count);

.. c:function:: LMQAPI LmqGetCompressedDataSize(const LMQ_COMPRESSEDDATA CompressedData, PSIZE_T CompressedBlobSize, PSIZE_T UncompressedDataSize)

    Gets the sizes recorded in a BLOB.

    :param CompressedData: The BLOB handle.

    :param CompressedBlobSize: An optional pointer to a variable that receives the size of the BLOB in bytes, header included.

    :param UncompressedDataSize: An optional pointer to a variable that receives the size of the original data in bytes.

    The function returns S_OK on success. A null handle, a handle whose BLOB header cannot be read, a BLOB with an incorrect header signature, and a BLOB whose header holds a size of zero or a size larger than LMQ_MAX_COMPRESSION_DATA_SIZE return HRESULT_FROM_WIN32(ERROR_INVALID_DATA).

.. code:: cpp

    SIZE_T BlobSize;
    SIZE_T OriginalSize;

    HRESULT hr = LmqGetCompressedDataSize(Blob,
                                          &BlobSize,
                                          &OriginalSize);

.. c:function:: LMQAPI LmqFreeCompressedData(PLMQ_COMPRESSEDDATA CompressedData)

    Frees a BLOB allocated by LmqCompressData().

    :param CompressedData: A pointer to the BLOB handle. The function sets the handle to null.

    .. note:: Free only BLOBs that LmqCompressData() allocated. Do not pass a handle from LmqPointerToCompressedData(): release that memory with the allocator that owns it.

.. code:: cpp

    HRESULT hr = LmqFreeCompressedData(&Blob);

.. c:function:: const LMQ_COMPRESSEDDATA LmqPointerToCompressedData(PCVOID Pointer)

    Converts a pointer to a copy of a BLOB to a BLOB handle. The copy can
    come from a file or from a network, for example. The function is an
    inline function of the header. It does not check the data.

    :param Pointer: A pointer to the first byte of the BLOB.

    The function returns the BLOB handle.

    .. note:: The sizes in a BLOB cannot be verified. Before you call LmqDecompressData(), compare the BLOB size from LmqGetCompressedDataSize() with the number of bytes received. Use the handle only with LmqDecompressData() and LmqGetCompressedDataSize().

.. code:: cpp

    LMQ_COMPRESSEDDATA Blob = LmqPointerToCompressedData(ReceivedBytes);

    SIZE_T BlobSize;

    HRESULT hr = LmqGetCompressedDataSize(Blob,
                                          &BlobSize,
                                          nullptr);

    if (SUCCEEDED(hr) && (BlobSize > ReceivedSize))
    {
        hr = HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
    }

.. seealso::

   * :doc:`../guide/tutorial-compressed-storage`
     for sizing a destination buffer and verifying a round trip.
   * :doc:`storage` for choosing compression when adding a stored value.
