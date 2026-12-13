******************************
LwMQ Hashing and Auxiliary API
******************************

These functions provide checksums, hashes, keyed authentication values,
key and entropy helpers, and text conversions.

Use the non-cryptographic hash and CRC functions to detect accidental changes
or produce lookup keys. Collisions are possible. For sender authentication,
select a keyed construction that meets the application protocol.
The HMAC-named APIs use the LwMQ-specific construction described below.
Applications manage key exchange and select payload encryption separately.

Header File
===========

.. code:: cpp

    #include <api-lwmq-hash.h>

Binaries
========

.. code:: cpp

    api-lwmq-hash-1-0.dll

Dependencies
============

.. code:: cpp

    None

Overview
========

Types
-----

.. code:: cpp

    LMQ_KEY
    LMQ_HASH
    LMQ_ENTROPY
    LMQ_HMAC
    LMQ_HMAC_CONTEXT

CRC Functions
-------------

- The Crc16 function produces a T10-DIF CRC.
- The Crc32 function produces a CRC-32 ISO/HDLC CRC.
- The Crc32C function produces a CRC-32C (CRC-32/ISCSI) CRC. It uses the
  CRC32 instructions of the processor when the processor has them.
- The Crc64 function produces a CRC-64/XZ (CRC-64/GO-ECMA) CRC.

As for the hashing functions, the count of bytes must be at least 1: a count
of zero returns ``E_INVALIDARG``.

Use CRCs to detect accidental data corruption. Choose the CRC type required
by the application protocol and its error-detection requirements. The four
functions implement the named standards. Match the algorithm as well as
the output width to the protocol.

Use checksums and non-cryptographic hashes to detect changes or index data.
For LwMQ's authentication format, see the keyed functions below.

.. code:: cpp

    LMQAPI
    LmqBytesToCrc16 (
        PCVOID Bytes,
        SIZE_T Count,
        PUINT16 Crc16
        );

    LMQAPI
    LmqBytesToCrc32 (
        PCVOID Bytes,
        SIZE_T Count,
        PUINT32 Crc32
        );

    LMQAPI
    LmqBytesToCrc32C (
        PCVOID Bytes,
        SIZE_T Count,
        PUINT32 Crc32c
        );

    LMQAPI
    LmqBytesToCrc64 (
        PCVOID Bytes,
        SIZE_T Count,
        PUINT64 Crc64
        );

Hashing Functions
-----------------

Use these non-cryptographic hashes for lookup keys and accidental-change
checks. Use a cryptographic authentication construction to authenticate data
or senders. ``LmqAreEqualHashes()`` compares two hash values.

.. code:: cpp

    LMQAPI
    LmqBytesToHash64 (
        PCVOID Bytes,
        SIZE_T Count,
        PUINT64 Hash
        );

    LMQAPI
    LmqBytesToHash (
        PCVOID Bytes,
        SIZE_T Count,
        PLMQ_HASH Hash
        );

    LMQAPI_BOOL
    LmqAreEqualHashes (
        PCLMQ_HASH Hash1,
        PCLMQ_HASH Hash2
        );

    //
    // C++ operators for 128-bit hash comparison.
    //

    bool operator==(const LMQ_HASH& Hash1, const LMQ_HASH& Hash2);

    bool operator!=(const LMQ_HASH& Hash1, const LMQ_HASH& Hash2);

HMAC Functions
--------------

The HMAC-named APIs compute 128-bit authentication values with a
format specific to LwMQ. They detect accidental and casual modification
of data exchanged by peers that share the key. Their protection is limited:
they provide neither a standard cryptographic HMAC nor resistance to
deliberate forgery. When a protocol requires a standard HMAC algorithm, use
an implementation of that specified algorithm.

Both peers need the same format and key. Applications provide replay
protection, payload encryption, key exchange, key storage, and protocol
freshness checks according to their protocol requirements.

Use ``LmqProtectKey()`` to protect a key in memory. Pass ``IsProtectedKey``
as TRUE when supplying a protected key. When the key is no longer needed,
call ``LmqEraseKey()`` for each copy held by the application.

For protocols that require standard cryptographic authentication, use a
corresponding cryptographic API, such as Windows `CNG`_.

.. _CNG: https://learn.microsoft.com/en-us/windows/win32/seccng/cng-portal

One-shot HMAC Functions
^^^^^^^^^^^^^^^^^^^^^^^

These functions compute or verify an authentication value with a supplied key.

.. code:: cpp

    LMQAPI
    LmqComputeHMAC (
        PCVOID Buffer,
        SIZE_T LengthBytes,
        PCLMQ_KEY Key,
        BOOL IsProtectedKey,
        PLMQ_HMAC HMAC
        );

    LMQAPI
    LmqVerifyHMAC (
        PCVOID Buffer,
        SIZE_T LengthBytes,
        PCLMQ_KEY Key,
        BOOL IsProtectedKey,
        PCLMQ_HMAC HMAC
        );

Buffer HMAC Functions
^^^^^^^^^^^^^^^^^^^^^

These functions use a context for repeated operations with the same key:

1. Call ``LmqInitHMACEx()``.
2. Call ``LmqComputeHMACEx()`` or ``LmqVerifyHMACEx()`` as needed.
3. Call ``LmqDestroyHMACEx()`` when the context is no longer needed.

Pass a protected key with ``IsProtectedKey`` set to TRUE. An attacker who
can inspect the process when it uses the key or context can read that
material. Apply process access controls in addition to memory protection.

.. code:: cpp

    LMQAPI
    LmqInitHMACEx (
        PCLMQ_KEY Key,
        BOOL IsProtectedKey,
        PLMQ_HMAC_CONTEXT Context
        );

    LMQAPI
    LmqComputeHMACEx (
        PCVOID Buffer,
        SIZE_T LengthBytes,
        PCLMQ_HMAC_CONTEXT Context,
        PLMQ_HMAC HMAC
        );

    LMQAPI
    LmqVerifyHMACEx (
        PCVOID Buffer,
        SIZE_T LengthBytes,
        PCLMQ_HMAC_CONTEXT Context,
        PCLMQ_HMAC HMAC
        );

    LMQAPI
    LmqDestroyHMACEx (
        PLMQ_HMAC_CONTEXT Context
        );

HMAC Equality Function and Operators
^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

``LmqAreEqualHMACs()`` compares a computed authentication value with an
expected value.

.. code:: cpp

    LMQAPI_BOOL
    LmqAreEqualHMACs (
        PCLMQ_HMAC HMAC1,
        PCLMQ_HMAC HMAC2
        );

    //
    // C++ operators for HMAC comparison.
    //

    bool operator==(const LMQ_HMAC& HMAC1, const LMQ_HMAC& HMAC2)

    bool operator!=(const LMQ_HMAC& HMAC1, const LMQ_HMAC& HMAC2)

Key Creation Functions
----------------------

The key generation functions create ``LMQ_KEY`` structures from ASCII
and Unicode strings, or byte arrays. They also generate RFC 4122 Type 4
random keys.

You can use the keys for HMAC computations, LwMQ Cache keys, or other
purposes. You can protect and unprotect them in memory with
``LmqProtectKey()`` and ``LmqUnprotectKey()``.

.. code:: cpp

    LMQAPI
    LmqStringToKeyA (
        PCSTR String,
        SIZE_T MaxLength,
        PLMQ_KEY Key
        );

    LMQAPI
    LmqStringToKeyW (
        PCWSTR String,
        SIZE_T MaxLength,
        PLMQ_KEY Key
        );

    #ifdef UNICODE
    #define LmqStringToKey  LmqStringToKeyW
    #else
    #define LmqStringToKey  LmqStringToKeyA
    #endif

    LMQAPI
    LmqBytesToKey (
        PCVOID Bytes,
        SIZE_T Count,
        PLMQ_KEY Key
        );

    LMQAPI
    LmqMakeRfc4122Key (
        PLMQ_KEY Key
        );

Key Protection Functions
------------------------

These functions protect keys in memory for use within one process instance.
Keep the protected representation within that process and its lifetime.

``LmqProtectKey()`` protects the key in place. Pass it to the HMAC functions
with ``IsProtectedKey`` set to TRUE. ``LmqUnprotectKey()`` writes an
unprotected copy to the supplied destination.

The process reads key material when it uses the key. Apply process access
controls. Call ``LmqEraseKey()`` on each copy that the application holds,
protected copies included, when that copy is no longer necessary.

.. code:: cpp

    LMQAPI
    LmqProtectKey (
        PLMQ_KEY KeyToProtectInPlace
        );

    LMQAPI
    LmqUnprotectKey (
        PCLMQ_KEY ProtectedKey,
        PLMQ_KEY UnprotectedDestinationKey
        );

    LMQAPI
    LmqEraseKey (
        PLMQ_KEY Key
        );

Entropy Generation Function
---------------------------

``LmqMakeEntropy()`` fills an ``LMQ_ENTROPY`` structure with random bytes
from the system cryptographic random number generator (``RtlGenRandom``).

.. code:: cpp

    LMQAPI
    LmqMakeEntropy (
        PLMQ_ENTROPY Entropy
        );

GUID/UUID To String Conversion Functions
----------------------------------------

The GUID conversion functions produce null-terminated ASCII or Unicode
strings, with lowercase hexadecimal letters and optional enclosing braces:

- ``xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx``
- ``{xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx}``

Supply the output capacity specified in the SDK headers.
``LmqAreEqualStringGuidsA()`` and ``LmqAreEqualStringGuidsW()`` compare
well-formed GUID strings, ignoring case and enclosing braces. Validate the
syntax and length of untrusted strings before calling these functions.

.. important::

    The caller must supply a buffer large enough to hold the result.

.. code:: cpp

    LMQAPI_VOID
    LmqGuidToStringA (
        REFGUID Guid,
        PCHAR Out // 37 ASCII chars
        );

    LMQAPI_VOID
    LmqGuidToStringW (
        REFGUID Guid,
        PWCHAR Out // 37 UNICODE chars (74 bytes)
        );

    LMQAPI_VOID
    LmqGuidToBracedStringA (
        REFGUID Guid,
        PCHAR Out // 39 ASCII chars
        );

    LMQAPI_VOID
    LmqGuidToBracedStringW (
        REFGUID Guid,
        PWCHAR Out // 39 UNICODE chars (78 bytes)
        );

    //
    // Compare well-formed GUID strings without regard to case or braces.
    // Inputs must have the required length; these functions do not validate
    // syntax, length, or null termination.
    //

    LMQAPI_BOOL
    LmqAreEqualStringGuidsA (
        const CHAR* Guid1,
        const CHAR* Guid2
        );

    LMQAPI_BOOL
    LmqAreEqualStringGuidsW (
        const WCHAR* Guid1,
        const WCHAR* Guid2
        );

    #ifdef UNICODE
    #define LmqGuidToString LmqGuidToStringW
    #define LmqGuidToBracedString LmqGuidToBracedStringW
    #else
    #define LmqGuidToString LmqGuidToStringA
    #define LmqGuidToBracedString LmqGuidToBracedStringA
    #endif

Generic Hex Conversion Functions
--------------------------------

These functions convert byte buffers to hexadecimal strings.
Use them to print hashes, CRCs, keys, and other binary data in
human-readable hexadecimal form.

These functions convert bytes in memory order. To format a little-endian
integer as a number, use an integer-formatting function or arrange its bytes
in the required display order.

.. important::

    The caller must supply a buffer large enough to hold the result.

.. code:: cpp

    LMQAPI_VOID
    LmqBytesToHexStringA (
        PCVOID Bytes,
        const SIZE_T Count,
        PCHAR Out // ((Count * 2) + 1) ASCII chars
        );

    LMQAPI_VOID
    LmqBytesToHexStringW (
        PCVOID Bytes,
        const SIZE_T Count,
        PWCHAR Out// ((Count * 2) + 1) UNICODE chars = (((Count * 2) + 1) * 2 bytes)
        );

    #ifdef UNICODE
    #define LmqBytesToHexString LmqBytesToHexStringW
    #else
    #define LmqBytesToHexString LmqBytesToHexStringA
    #endif

.. note::

    Capacity requirements above include the null terminator. ``Cch`` means
    a count of characters; ``Cb`` means a count of bytes. Check size
    calculations for overflow before allocating a buffer.

Base64 Conversion Functions
---------------------------

These functions convert byte buffers to and from Base64.

.. important::

    Base64 output is a counted byte sequence. For a C string, allocate one
    extra byte and write a null terminator after the returned encoded size.

    The encoded size passed to the decoder must not include an
    added null terminator.

.. code:: cpp

    LMQAPI
    LmqBytesToBase64 (
        PCVOID Bytes,
        const SIZE_T Count,
        PVOID Encoded,
        PSIZE_T EncodedSize
        );

    LMQAPI
    LmqBase64ToBytes (
        PCVOID Encoded,
        const SIZE_T EncodedSize,
        PVOID Bytes,
        PSIZE_T Count
        );

    //
    // Helper macros for buffer size computations
    //

    #define LmqInputSizeToBase64BufferSize(__InputSize__)

    #define LmqBase64BufferSizeToMaxOutputSize(__EncodedSize__)

Functions
=========

The functions that take a byte count return ``E_INVALIDARG`` for a count of
zero, unless their description says otherwise.

CRC Functions
-------------

.. c:function:: LMQAPI LmqBytesToCrc16(PCVOID Bytes, SIZE_T Count, PUINT16 Crc16)

    Computes the CRC-16/T10-DIF of a buffer.

    :param Bytes: A pointer to the data.

    :param Count: The size of the data in bytes, at least 1.

    :param Crc16: A pointer to a variable that receives the CRC.

    The function returns S_OK on success, and E_INVALIDARG for a Count of zero.

.. code:: cpp

    UINT16 Crc16;

    HRESULT hr = LmqBytesToCrc16(Data,
                                 DataSize,
                                 &Crc16);

.. c:function:: LMQAPI LmqBytesToCrc32(PCVOID Bytes, SIZE_T Count, PUINT32 Crc32)

    Computes the CRC-32/ISO-HDLC of a buffer.

    :param Bytes: A pointer to the data.

    :param Count: The size of the data in bytes, at least 1.

    :param Crc32: A pointer to a variable that receives the CRC.

    The function returns S_OK on success, and E_INVALIDARG for a Count of zero.

.. code:: cpp

    UINT32 Crc32;

    HRESULT hr = LmqBytesToCrc32(Data,
                                 DataSize,
                                 &Crc32);

.. c:function:: LMQAPI LmqBytesToCrc32C(PCVOID Bytes, SIZE_T Count, PUINT32 Crc32c)

    Computes the CRC-32C (CRC-32/ISCSI, Castagnoli polynomial ``0x1EDC6F41``)
    of a buffer. The CRC-32C of the ASCII string ``123456789`` is
    ``0xE3069283``.

    :param Bytes: A pointer to the data.

    :param Count: The size of the data in bytes, at least 1.

    :param Crc32c: A pointer to a variable that receives the CRC.

    The function returns S_OK on success, and E_INVALIDARG for a Count of zero.

.. code:: cpp

    UINT32 Crc32c;

    HRESULT hr = LmqBytesToCrc32C(Data,
                                  DataSize,
                                  &Crc32c);

.. c:function:: LMQAPI LmqBytesToCrc64(PCVOID Bytes, SIZE_T Count, PUINT64 Crc64)

    Computes the CRC-64/XZ (CRC-64/GO-ECMA) of a buffer.

    :param Bytes: A pointer to the data.

    :param Count: The size of the data in bytes, at least 1.

    :param Crc64: A pointer to a variable that receives the CRC.

    The function returns S_OK on success, and E_INVALIDARG for a Count of zero.

.. code:: cpp

    UINT64 Crc64;

    HRESULT hr = LmqBytesToCrc64(Data,
                                 DataSize,
                                 &Crc64);

Hashing Functions
-----------------

.. c:function:: LMQAPI LmqBytesToHash64(PCVOID Bytes, SIZE_T Count, PUINT64 Hash)

    Computes a non-cryptographic 64-bit hash of a buffer. Different data can
    have the same hash.

    :param Bytes: A pointer to the data.

    :param Count: The size of the data in bytes, at least 1.

    :param Hash: A pointer to a variable that receives the hash.

    The function returns S_OK on success, and E_INVALIDARG for a Count of zero.

.. code:: cpp

    UINT64 Hash;

    HRESULT hr = LmqBytesToHash64(Data,
                                  DataSize,
                                  &Hash);

.. c:function:: LMQAPI LmqBytesToHash(PCVOID Bytes, SIZE_T Count, PLMQ_HASH Hash)

    Computes a non-cryptographic 128-bit hash of a buffer. Different data
    can have the same hash.

    :param Bytes: A pointer to the data.

    :param Count: The size of the data in bytes, at least 1.

    :param Hash: A pointer to an LMQ_HASH that receives the hash.

    The function returns S_OK on success, and E_INVALIDARG for a Count of zero.

.. code:: cpp

    LMQ_HASH Hash;

    HRESULT hr = LmqBytesToHash(Data,
                                DataSize,
                                &Hash);

.. c:function:: LMQAPI_BOOL LmqAreEqualHashes(PCLMQ_HASH Hash1, PCLMQ_HASH Hash2)

    Compares two 128-bit hashes.

    :param Hash1: A pointer to the first hash.

    :param Hash2: A pointer to the second hash.

    The function returns TRUE if the hashes are equal, and FALSE otherwise. In C++, the ``==`` and ``!=`` operators of LMQ_HASH call this function.

.. code:: cpp

    BOOL Equal = LmqAreEqualHashes(&Hash1,
                                   &Hash2);

HMAC Functions
--------------

The HMAC functions use the construction specific to LwMQ that is described
above. It is not a standard HMAC. For standard authentication, use a
cryptographic API, such as Windows `CNG`_.

.. c:function:: LMQAPI LmqComputeHMAC(PCVOID Buffer, SIZE_T LengthBytes, PCLMQ_KEY Key, BOOL IsProtectedKey, PLMQ_HMAC HMAC)

    Computes a 128-bit authentication value for a buffer with a key.

    :param Buffer: A pointer to the data.

    :param LengthBytes: The size of the data in bytes, at least 1.

    :param Key: A pointer to the 16-byte key.

    :param IsProtectedKey: TRUE if the key was protected with LmqProtectKey() in this process, and FALSE otherwise.

    :param HMAC: A pointer to an LMQ_HMAC that receives the authentication value.

    The function returns S_OK on success, E_INVALIDARG for a LengthBytes of zero, or the error of the key unprotection.

.. code:: cpp

    LMQ_HMAC HMAC;

    HRESULT hr = LmqComputeHMAC(Message,
                                MessageSize,
                                &Key,
                                FALSE, // The key is not protected.
                                &HMAC);

.. c:function:: LMQAPI LmqVerifyHMAC(PCVOID Buffer, SIZE_T LengthBytes, PCLMQ_KEY Key, BOOL IsProtectedKey, PCLMQ_HMAC HMAC)

    Computes the authentication value of a buffer and compares it with an
    expected value. The comparison takes the same time for all values.

    :param Buffer: A pointer to the data.

    :param LengthBytes: The size of the data in bytes, at least 1.

    :param Key: A pointer to the 16-byte key.

    :param IsProtectedKey: TRUE if the key was protected with LmqProtectKey() in this process, and FALSE otherwise.

    :param HMAC: A pointer to the expected authentication value.

    The function returns S_OK if the values are equal, and HRESULT_FROM_NT(STATUS_INVALID_SIGNATURE) if they are not. It returns the errors of LmqComputeHMAC() for other failures.

.. code:: cpp

    HRESULT hr = LmqVerifyHMAC(Message,
                               MessageSize,
                               &Key,
                               FALSE, // The key is not protected.
                               &ReceivedHMAC);

.. c:function:: LMQAPI LmqInitHMACEx(PCLMQ_KEY Key, BOOL IsProtectedKey, PLMQ_HMAC_CONTEXT Context)

    Prepares a context for repeated authentication with the same key.

    :param Key: A pointer to the 16-byte key.

    :param IsProtectedKey: TRUE if the key was protected with LmqProtectKey() in this process, and FALSE otherwise. With TRUE, the function also protects the context in memory, and only this process can use it.

    :param Context: A pointer to an LMQ_HMAC_CONTEXT that receives the context. Destroy it with LmqDestroyHMACEx().

    The function returns S_OK on success, or the error of the key unprotection or of the context protection.

.. code:: cpp

    LMQ_HMAC_CONTEXT Context;

    HRESULT hr = LmqInitHMACEx(&Key,
                               TRUE, // The key is protected.
                               &Context);

.. c:function:: LMQAPI LmqComputeHMACEx(PCVOID Buffer, SIZE_T LengthBytes, PCLMQ_HMAC_CONTEXT Context, PLMQ_HMAC HMAC)

    Computes a 128-bit authentication value with a context from
    LmqInitHMACEx(). The result is equal to the result of LmqComputeHMAC()
    with the same key.

    :param Buffer: A pointer to the data.

    :param LengthBytes: The size of the data in bytes, at least 1.

    :param Context: A pointer to the context from LmqInitHMACEx().

    :param HMAC: A pointer to an LMQ_HMAC that receives the authentication value.

    The function returns S_OK on success, E_INVALIDARG for a LengthBytes of zero, or the error of the context unprotection.

.. code:: cpp

    LMQ_HMAC HMAC;

    HRESULT hr = LmqComputeHMACEx(Message,
                                  MessageSize,
                                  &Context,
                                  &HMAC);

.. c:function:: LMQAPI LmqVerifyHMACEx(PCVOID Buffer, SIZE_T LengthBytes, PCLMQ_HMAC_CONTEXT Context, PCLMQ_HMAC HMAC)

    Computes the authentication value of a buffer with a context from
    LmqInitHMACEx() and compares it with an expected value. The comparison
    takes the same time for all values.

    :param Buffer: A pointer to the data.

    :param LengthBytes: The size of the data in bytes, at least 1.

    :param Context: A pointer to the context from LmqInitHMACEx().

    :param HMAC: A pointer to the expected authentication value.

    The function returns S_OK if the values are equal, and HRESULT_FROM_NT(STATUS_INVALID_SIGNATURE) if they are not. It returns the errors of LmqComputeHMACEx() for other failures.

.. code:: cpp

    HRESULT hr = LmqVerifyHMACEx(Message,
                                 MessageSize,
                                 &Context,
                                 &ReceivedHMAC);

.. c:function:: LMQAPI LmqDestroyHMACEx(PLMQ_HMAC_CONTEXT Context)

    Erases a context from LmqInitHMACEx().

    :param Context: A pointer to the context to erase. The context is not usable after the call.

    The function returns S_OK.

.. code:: cpp

    HRESULT hr = LmqDestroyHMACEx(&Context);

.. c:function:: LMQAPI_BOOL LmqAreEqualHMACs(PCLMQ_HMAC HMAC1, PCLMQ_HMAC HMAC2)

    Compares two authentication values. The comparison takes the same time
    for all values.

    :param HMAC1: A pointer to the first value.

    :param HMAC2: A pointer to the second value.

    The function returns TRUE if the values are equal, and FALSE otherwise. In C++, the ``==`` and ``!=`` operators of LMQ_HMAC call this function.

.. code:: cpp

    BOOL Equal = LmqAreEqualHMACs(&ComputedHMAC,
                                  &ReceivedHMAC);

Key Functions
-------------

.. c:function:: LMQAPI LmqStringToKeyA(PCSTR String, SIZE_T MaxLength, PLMQ_KEY Key)

    Derives a key from a null-terminated ASCII string with a
    non-cryptographic 128-bit hash. Different strings can give the same key.

    :param String: A pointer to the null-terminated string. The string must contain at least one character.

    :param MaxLength: The maximum number of characters to read, terminator included, from 1 to STRSAFE_MAX_CCH. It is a limit, not the length of the string.

    :param Key: A pointer to an LMQ_KEY that receives the key.

    The function returns S_OK on success. It returns E_INVALIDARG (STRSAFE_E_INVALID_PARAMETER) in these conditions:

    - MaxLength is zero or larger than STRSAFE_MAX_CCH.
    - The string has no terminator within MaxLength characters.
    - The string is empty.

.. code:: cpp

    LMQ_KEY Key;

    HRESULT hr = LmqStringToKeyA("orders/2026/11/07",
                                 256,
                                 &Key);

.. c:function:: LMQAPI LmqStringToKeyW(PCWSTR String, SIZE_T MaxLength, PLMQ_KEY Key)

    Derives a key from a null-terminated Unicode string with a
    non-cryptographic 128-bit hash. Different strings can give the same key.

    :param String: A pointer to the null-terminated string. The string must contain at least one character.

    :param MaxLength: The maximum number of characters to read, terminator included, from 1 to STRSAFE_MAX_CCH.

    :param Key: A pointer to an LMQ_KEY that receives the key.

    The function returns the codes of LmqStringToKeyA().

.. code:: cpp

    LMQ_KEY Key;

    HRESULT hr = LmqStringToKeyW(L"orders/2026/11/07",
                                 256,
                                 &Key);

.. c:function:: LMQAPI LmqBytesToKey(PCVOID Bytes, SIZE_T Count, PLMQ_KEY Key)

    Derives a key from a buffer with a non-cryptographic 128-bit hash.
    Different data can give the same key.

    :param Bytes: A pointer to the data.

    :param Count: The size of the data in bytes, at least 1.

    :param Key: A pointer to an LMQ_KEY that receives the key.

    The function returns S_OK on success, and E_INVALIDARG for a Count of zero.

.. code:: cpp

    LMQ_KEY Key;

    HRESULT hr = LmqBytesToKey(Record,
                               RecordSize,
                               &Key);

.. c:function:: LMQAPI LmqMakeRfc4122Key(PLMQ_KEY Key)

    Creates a random key in the format of an RFC 4122 version 4 GUID.
    122 of the 128 bits are random. Six bits in bytes 7 and 8 are fixed.

    :param Key: A pointer to an LMQ_KEY that receives the key.

    The function returns S_OK on success, or the error of CoCreateGuid().

.. code:: cpp

    LMQ_KEY Key;

    HRESULT hr = LmqMakeRfc4122Key(&Key);

.. c:function:: LMQAPI LmqMakeEntropy(PLMQ_ENTROPY Entropy)

    Fills an LMQ_ENTROPY with 16 random bytes from the system cryptographic
    random number generator (RtlGenRandom).

    :param Entropy: A pointer to an LMQ_ENTROPY that receives the random bytes.

    The function returns S_OK on success, and E_FAIL if the random number generator fails.

.. code:: cpp

    LMQ_ENTROPY Entropy;

    HRESULT hr = LmqMakeEntropy(&Entropy);

.. c:function:: LMQAPI LmqProtectKey(PLMQ_KEY KeyToProtectInPlace)

    Encrypts a key in place in process memory. Only the same process, during
    the same run, can unprotect the key.

    :param KeyToProtectInPlace: A pointer to the key to protect.

    The function returns S_OK on success, or the error of the memory encryption.

.. code:: cpp

    HRESULT hr = LmqProtectKey(&Key);

.. c:function:: LMQAPI LmqUnprotectKey(PCLMQ_KEY ProtectedKey, PLMQ_KEY UnprotectedDestinationKey)

    Decrypts a key that LmqProtectKey() protected in the same process.

    :param ProtectedKey: A pointer to the protected key.

    :param UnprotectedDestinationKey: A pointer to an LMQ_KEY that receives the unprotected key. Pass the ProtectedKey address to unprotect the key in place. Two different addresses must not overlap. On failure, the function erases a destination that is different from ProtectedKey.

    The function returns S_OK on success, or the error of the memory decryption.

.. code:: cpp

    LMQ_KEY ClearKey;

    HRESULT hr = LmqUnprotectKey(&ProtectedKey,
                                 &ClearKey);

    // ... use ClearKey, then erase it.

    LmqEraseKey(&ClearKey);

.. c:function:: LMQAPI LmqEraseKey(PLMQ_KEY Key)

    Overwrites a key with zeros. The compiler does not remove this write.

    :param Key: A pointer to the key to erase.

    The function returns S_OK.

.. code:: cpp

    HRESULT hr = LmqEraseKey(&Key);

GUID and Hexadecimal String Functions
-------------------------------------

.. c:function:: LMQAPI_VOID LmqGuidToStringA(REFGUID Guid, PCHAR Out)

    Converts a GUID to the ASCII form xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx,
    with lowercase hexadecimal digits.

    :param Guid: The GUID to convert.

    :param Out: A pointer to a buffer of at least 37 characters. The function writes 37 characters, the null terminator included.

.. code:: cpp

    CHAR Text[37];

    LmqGuidToStringA(Guid,
                     Text);

.. c:function:: LMQAPI_VOID LmqGuidToStringW(REFGUID Guid, PWCHAR Out)

    Converts a GUID to the Unicode form xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx,
    with lowercase hexadecimal digits.

    :param Guid: The GUID to convert.

    :param Out: A pointer to a buffer of at least 37 characters (74 bytes). The function writes 37 characters, the null terminator included.

.. code:: cpp

    WCHAR Text[37];

    LmqGuidToStringW(Guid,
                     Text);

.. c:function:: LMQAPI_VOID LmqGuidToBracedStringA(REFGUID Guid, PCHAR Out)

    Converts a GUID to the ASCII form {xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx},
    with lowercase hexadecimal digits.

    :param Guid: The GUID to convert.

    :param Out: A pointer to a buffer of at least 39 characters. The function writes 39 characters, the null terminator included.

.. code:: cpp

    CHAR Text[39];

    LmqGuidToBracedStringA(Guid,
                           Text);

.. c:function:: LMQAPI_VOID LmqGuidToBracedStringW(REFGUID Guid, PWCHAR Out)

    Converts a GUID to the Unicode form {xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx},
    with lowercase hexadecimal digits.

    :param Guid: The GUID to convert.

    :param Out: A pointer to a buffer of at least 39 characters (78 bytes). The function writes 39 characters, the null terminator included.

.. code:: cpp

    WCHAR Text[39];

    LmqGuidToBracedStringW(Guid,
                           Text);

.. c:function:: LMQAPI_BOOL LmqAreEqualStringGuidsA(const CHAR* Guid1, const CHAR* Guid2)

    Compares two ASCII GUID strings. The comparison ignores the case of the
    letters and an opening brace.

    :param Guid1: A pointer to the first GUID string. The function reads 37 characters if the string starts with a brace, and 36 characters otherwise. It does not read the closing brace or the terminator.

    :param Guid2: A pointer to the second GUID string, with the same rules.

    The function returns TRUE if the GUIDs are equal, and FALSE otherwise.

    .. note:: The function does not validate the characters. Two strings that are not well-formed GUIDs can compare equal. Validate untrusted strings before the call.

.. code:: cpp

    BOOL Equal = LmqAreEqualStringGuidsA("{0f8fad5b-d9cb-469f-a165-70867728950e}",
                                         "0F8FAD5B-D9CB-469F-A165-70867728950E");

.. c:function:: LMQAPI_BOOL LmqAreEqualStringGuidsW(const WCHAR* Guid1, const WCHAR* Guid2)

    Compares two Unicode GUID strings. The comparison ignores the case of the
    letters and an opening brace.

    :param Guid1: A pointer to the first GUID string. The function reads 37 characters if the string starts with a brace, and 36 characters otherwise.

    :param Guid2: A pointer to the second GUID string, with the same rules.

    The function returns TRUE if the GUIDs are equal, and FALSE otherwise. The validation note of LmqAreEqualStringGuidsA() applies.

.. code:: cpp

    BOOL Equal = LmqAreEqualStringGuidsW(L"{0f8fad5b-d9cb-469f-a165-70867728950e}",
                                         L"0F8FAD5B-D9CB-469F-A165-70867728950E");

.. c:function:: LMQAPI_VOID LmqBytesToHexStringA(PCVOID Bytes, const SIZE_T Count, PCHAR Out)

    Converts bytes to an ASCII hexadecimal string, in memory order.

    :param Bytes: A pointer to the bytes.

    :param Count: The number of bytes. Zero gives an empty string.

    :param Out: A pointer to a buffer of at least (Count * 2) + 1 characters. The function writes (Count * 2) + 1 characters, the null terminator included.

.. code:: cpp

    CHAR Text[(sizeof(LMQ_HASH) * 2) + 1];

    LmqBytesToHexStringA(&Hash,
                         sizeof(Hash),
                         Text);

.. c:function:: LMQAPI_VOID LmqBytesToHexStringW(PCVOID Bytes, const SIZE_T Count, PWCHAR Out)

    Converts bytes to a Unicode hexadecimal string, in memory order.

    :param Bytes: A pointer to the bytes.

    :param Count: The number of bytes. Zero gives an empty string.

    :param Out: A pointer to a buffer of at least (Count * 2) + 1 characters, which is ((Count * 2) + 1) * 2 bytes. The function writes (Count * 2) + 1 characters, the null terminator included.

.. code:: cpp

    WCHAR Text[(sizeof(LMQ_HASH) * 2) + 1];

    LmqBytesToHexStringW(&Hash,
                         sizeof(Hash),
                         Text);

Base64 Functions
----------------

.. c:function:: LMQAPI LmqBytesToBase64(PCVOID Bytes, const SIZE_T Count, PVOID Encoded, PSIZE_T EncodedSize)

    Encodes bytes in Base64, with padding. The output has no null terminator.

    :param Bytes: A pointer to the bytes.

    :param Count: The number of bytes. Zero gives an empty output.

    :param Encoded: A pointer to the output buffer.

    :param EncodedSize: A pointer to a variable. On input, it holds the size of the output buffer in bytes, at least LmqInputSizeToBase64BufferSize(Count). On output, it holds the number of bytes written.

    The function returns S_OK on success. If the buffer is too small, it returns HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER), and the variable receives the necessary size.

.. code:: cpp

    CHAR Encoded[LmqInputSizeToBase64BufferSize(sizeof(LMQ_KEY))];
    SIZE_T EncodedSize = sizeof(Encoded);

    HRESULT hr = LmqBytesToBase64(&Key,
                                  sizeof(Key),
                                  Encoded,
                                  &EncodedSize);

.. c:function:: LMQAPI LmqBase64ToBytes(PCVOID Encoded, const SIZE_T EncodedSize, PVOID Bytes, PSIZE_T Count)

    Decodes Base64 text to bytes.

    :param Encoded: A pointer to the Base64 text.

    :param EncodedSize: The size of the text in bytes, without a null terminator.

    :param Bytes: A pointer to the output buffer. A buffer of LmqBase64BufferSizeToMaxOutputSize(EncodedSize) bytes is sufficient.

    :param Count: A pointer to a variable. On input, it holds the size of the output buffer in bytes. On output, it holds the number of bytes written.

    The function returns S_OK on success. If the buffer is too small, it returns HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER), and the variable receives the necessary size. Text that is not valid Base64 returns E_INVALIDARG. The variable then holds the number of bytes decoded before the invalid character; discard the output.

.. code:: cpp

    BYTE Decoded[sizeof(LMQ_KEY) + 2];
    SIZE_T Count = sizeof(Decoded);

    HRESULT hr = LmqBase64ToBytes(Encoded,
                                  EncodedSize,
                                  Decoded,
                                  &Count);

.. seealso::

   * :doc:`../guide/tutorial-keys-and-authentication`
     for key generation, encoding, and matching authentication tags.
   * :doc:`../guide/tutorial-files`
     for checksums and a digest of file contents.
