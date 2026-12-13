##########################################
Keys, Message Authentication and Encodings
##########################################

This tutorial builds a small C program with the LwMQ hashing component.
The program derives lookup keys from text and from bytes, generates a random
secret key, protects that key in memory, authenticates a record with the
LwMQ HMAC, rejects a changed record, and converts keys and authentication
values to text for logs and text protocols. The last section adds an
authentication value to each message on an LwMQ channel. The code comes
from three samples that you can build and run: ``Hashing/KeyProtection``,
``Hashing/AuthenticatedPayload``, and ``Messaging/MiniChatHMAC``. See
:doc:`samples` for the build instructions and :doc:`../api/hashing` for the
reference of every function on this page.

.. tip::

   Run :ref:`the sample instructions <run-authentication-samples>` before working through the code.

   Start with ``AuthenticatedPayload``. Check that the original payload passes
   and the modified payload fails authentication. Then use ``KeyProtection``
   to see the key encodings and memory protection operations.

.. contents:: On this page
   :local:
   :depth: 1

Prerequisites
=============

Install the SDK as :doc:`getting-started` describes, and include
``api-lwmq-hash.h``. The header links ``api-lwmq-hash-1-0.lib`` with a
``#pragma comment(lib, ...)`` directive, and the application loads
``api-lwmq-hash-1-0.dll`` at run time. The hashing component has no
dependencies and no initialization call. The last section also includes
``api-lwmq-messaging.h`` and calls ``LmqInitialize()`` before its messaging
calls.

The header compiles as C and as C++, and the snippets on this page are C.
They check every ``HRESULT`` with the ``CHECK_HR`` macro below, which
returns the first failure to the caller. The samples are C++ programs that
use the Windows Implementation Libraries (WIL) macros of
``api-lwmq-samples-common.h`` instead, and they exit on the first failure.

.. code:: cpp

    #include <stdio.h>
    #include <api-lwmq-hash.h>

    #define CHECK_HR(__expr__)                        \
        do                                            \
        {                                             \
            const HRESULT CheckedResult = (__expr__); \
                                                      \
            if (FAILED(CheckedResult))                \
            {                                         \
                return CheckedResult;                 \
            }                                         \
        } while (0)

The functions work with four 16-byte structures: ``LMQ_KEY`` holds a key,
``LMQ_HASH`` a 128-bit hash, ``LMQ_HMAC`` an authentication value, and
``LMQ_ENTROPY`` random bytes. Each is aligned on 16 bytes and is a union of
views of the same bytes, such as ``AsGuid`` and ``AsByteArray[16]``.
``LMQ_HMAC_CONTEXT`` is an opaque 160-byte structure that
``LmqInitHMACEx()`` prepares for repeated authentication with one key.

The program prints the values it computes in hexadecimal.
``LmqBytesToHexStringA()`` converts bytes in memory order and writes
``(Count * 2) + 1`` characters, the null terminator included. The buffer
must have that capacity.

.. code:: cpp

    VOID
    PrintValue (
        PCSTR Label,
        PCVOID Value
        )
    {
        CHAR Hex[(sizeof(LMQ_KEY) * 2) + 1];

        LmqBytesToHexStringA(Value, sizeof(LMQ_KEY), &Hex[0]);

        printf("%-36s %s\n", Label, &Hex[0]);
    }

Making Keys
===========

Three functions fill an ``LMQ_KEY``:

- ``LmqStringToKeyW()`` and ``LmqStringToKeyA()`` derive a key from a
  null-terminated string of at least one character with a non-cryptographic
  128-bit hash. The second argument is the maximum number of characters to
  read, terminator included, from 1 to ``STRSAFE_MAX_CCH``. It is a limit
  that guards against a missing terminator, not the length of the string.
  A limit of zero or above ``STRSAFE_MAX_CCH``, a string without a
  terminator within the limit, and an empty string return ``E_INVALIDARG``;
  ``STRSAFE_E_INVALID_PARAMETER`` has the same value.
  ``LmqStringToKey()`` selects the variant that matches ``UNICODE``.
- ``LmqBytesToKey()`` derives a key from a buffer of at least one byte with
  the same kind of hash. A count of zero returns ``E_INVALIDARG``.
- ``LmqMakeRfc4122Key()`` creates a random key in the format of an RFC 4122
  version 4 GUID. 122 of the 128 bits are random; six bits in bytes 7 and 8
  are fixed. On failure, the function returns the error of
  ``CoCreateGuid()``.

A derived key is deterministic: the same input always gives the same key,
and different inputs can give the same key. Derived keys suit lookups in a
cache or a store when the application accepts this collision risk; see
:doc:`caching` and :doc:`storage`. When keys must be unique, generate them
with ``LmqMakeRfc4122Key()``. Peers that
derive a shared key from the same text must call the same function:
``LmqStringToKeyA()`` hashes the bytes of the narrow string and
``LmqStringToKeyW()`` hashes the bytes of the UTF-16 string, so the two
functions hash different byte sequences for the same text. The application
distributes a shared key to its peers; LwMQ does not exchange keys.

``LmqMakeEntropy()`` fills an ``LMQ_ENTROPY`` with 16 bytes from the system
cryptographic random number generator, for applications that need 16 random
bytes that are not a key, such as the additional entropy of an encrypted
cache entry; see :doc:`tutorial-secure-cache`.

.. code:: cpp

    HRESULT
    MakeKeys (
        PCWSTR Name,
        PLMQ_KEY NameKey,
        PLMQ_KEY RecordKey,
        PLMQ_KEY Secret
        )
    {
        const CHAR Record[] = "Order 1042: 3 x widget, ship 2026-11-07";

        //
        // The maximum length is a limit, not the length of the string.
        // A Windows command line has at most 32,767 characters.
        //

        CHECK_HR(LmqStringToKeyW(Name, 32768, NameKey));
        CHECK_HR(LmqBytesToKey(&Record[0], sizeof(Record), RecordKey));
        CHECK_HR(LmqMakeRfc4122Key(Secret));

        PrintValue("LmqStringToKeyW, key from the text:", NameKey);
        PrintValue("LmqBytesToKey, key from the record:", RecordKey);
        PrintValue("LmqMakeRfc4122Key, random key:", Secret);

        return S_OK;
    }

Protecting a Key in Memory
==========================

``LmqProtectKey()`` encrypts a key in place in process memory. Only the same
process, during the same run, can unprotect it. The protected form is of no
use to another process or to a later run: do not store it and do not send
it. While a key rests in its protected form, the clear key does not go into
a dump of the process.

The HMAC functions accept a protected key: pass ``TRUE`` as
``IsProtectedKey``. The function works on its own copy of the key and
erases that copy, so the key that the application holds stays protected.
For a call that needs the clear key, follow the pattern that
``LmqUnprotectKey()`` documents:

1. Keep the protected key at rest.
2. Copy the protected key.
3. Unprotect the copy in place, with the same address as source and
   destination.
4. Use the copy.
5. Erase the copy with ``LmqEraseKey()``.

``LmqUnprotectKey()`` can also write the clear key to a different
``LMQ_KEY``. The two structures must not overlap. On failure, the function
erases a destination that is different from the source. ``LmqEraseKey()``
overwrites a key with zeros, and the compiler does not remove this write.
Call it for every copy that the application holds, the protected copy
included, when the key is no longer needed. An attacker who can inspect the
process while it uses the key can access that material: apply process
access controls as well as memory protection.

.. code:: cpp

    HRESULT
    ProtectAndUse (
        PLMQ_KEY Secret,
        PCVOID Record,
        SIZE_T RecordSize
        )
    {
        LMQ_KEY Copy;
        LMQ_HMAC Expected;
        LMQ_HMAC Computed;
        HRESULT hr;

        //
        // Protect the secret where it rests, then use it in its
        // protected form.
        //

        CHECK_HR(LmqProtectKey(Secret));
        CHECK_HR(LmqComputeHMAC(Record, RecordSize, Secret, TRUE, &Expected));

        //
        // Copy the protected key, unprotect the copy in place, use the
        // copy, then erase it. The protected key stays at rest.
        //

        Copy = *Secret;

        hr = LmqUnprotectKey(&Copy, &Copy);

        if (SUCCEEDED(hr))
        {
            hr = LmqComputeHMAC(Record, RecordSize, &Copy, FALSE, &Computed);
        }

        //
        // Erase the copy on every path, then report the first failure.
        //

        CHECK_HR(LmqEraseKey(&Copy));
        CHECK_HR(hr);

        PrintValue("LmqProtectKey, protected in place:", Secret);
        PrintValue("LmqComputeHMAC, protected key:", &Expected);
        PrintValue("LmqComputeHMAC, unprotected copy:", &Computed);

        //
        // Both calls give the same value.
        //

        if (!LmqAreEqualHMACs(&Expected, &Computed))
        {
            return E_UNEXPECTED;
        }

        return S_OK;
    }

Authenticating Data with the LwMQ HMAC
======================================

.. figure:: /diagrams/guide-tutorial-keys-and-authentication-verify-tag.svg
   :alt: Recompute and compare an authentication tag. The sender computes a tag over the record with a secret key. The receiver recomputes it with the same key and checks the received tag.
   :width: 464px
   :figclass: lwmq-diagram

.. important::

    The HMAC-named functions compute 128-bit authentication values with a
    construction that is specific to LwMQ. The construction detects
    accidental and casual modification of data exchanged by peers that
    share the key. It is not a standard HMAC, and it does not protect
    against deliberate forgery. When a protocol requires a standard HMAC
    algorithm, use an implementation of that specified algorithm. For
    protocols that require standard cryptographic authentication, use a
    corresponding cryptographic API, such as Windows `CNG`_.

.. _CNG: https://learn.microsoft.com/en-us/windows/win32/seccng/cng-portal

Both peers need the same format and key. Applications provide replay
protection, payload encryption, key exchange, key storage, and protocol
freshness checks according to their protocol requirements. Adding an
authentication value to a message is an application protocol decision:
selecting a transport does not apply one. See :doc:`supporting-features`.

``LmqComputeHMAC()`` computes the authentication value of a buffer of at
least one byte with a key. ``LmqVerifyHMAC()`` computes the value of the
buffer again and compares it with the expected value. It returns ``S_OK``
when the values are equal and ``HRESULT_FROM_NT(STATUS_INVALID_SIGNATURE)``
when they are not. ``STATUS_INVALID_SIGNATURE`` is defined in
``ntstatus.h``, and ``NTSTATUS`` in ``winternl.h``; a program that includes
neither can compare the result with the value of that ``HRESULT``,
``0xD000A000``. Both functions return ``E_INVALIDARG`` for a length of zero,
and the error of the key unprotection when a protected key cannot be
unprotected. Send the authentication value with the data, never the key.

.. code:: cpp

    HRESULT
    RejectChangedRecord (
        PCLMQ_KEY Secret
        )
    {
        const CHAR Record[] = "Order 1042: 3 x widget, ship 2026-11-07";
        const CHAR Changed[] = "Order 1042: 4 x widget, ship 2026-11-07";
        LMQ_HMAC Hmac;

        //
        // The key is protected: IsProtectedKey is TRUE.
        //

        CHECK_HR(LmqComputeHMAC(&Record[0], sizeof(Record), Secret, TRUE, &Hmac));
        CHECK_HR(LmqVerifyHMAC(&Record[0], sizeof(Record), Secret, TRUE, &Hmac));

        //
        // The changed record fails the check with
        // HRESULT_FROM_NT(STATUS_INVALID_SIGNATURE).
        //

        if (SUCCEEDED(LmqVerifyHMAC(&Changed[0], sizeof(Changed), Secret, TRUE, &Hmac)))
        {
            return E_UNEXPECTED;
        }

        return S_OK;
    }

Reusing a Prepared Context
==========================

An application that authenticates many buffers with one key prepares a
context once and reuses it:

1. Call ``LmqInitHMACEx()`` with the key. With ``IsProtectedKey`` set to
   ``TRUE``, the function also protects the context in memory, and only
   this process can use it.
2. Call ``LmqComputeHMACEx()`` and ``LmqVerifyHMACEx()`` as needed. The
   result of ``LmqComputeHMACEx()`` is equal to the result of
   ``LmqComputeHMAC()`` with the same key, so a peer can verify it with
   either function. Like ``LmqVerifyHMAC()``, ``LmqVerifyHMACEx()`` returns
   ``S_OK`` or ``HRESULT_FROM_NT(STATUS_INVALID_SIGNATURE)``.
3. Call ``LmqDestroyHMACEx()`` when the context is no longer needed. It
   erases the context, which is not usable after the call. Then erase the
   key.

``AuthenticatedPayload`` runs this sequence, verifies a payload, and rejects
a changed payload:

.. code:: cpp

    HRESULT
    AuthenticatePayloads (
        VOID
        )
    {
        LMQ_KEY Key;
        LMQ_HMAC Hmac;
        LMQ_HMAC_CONTEXT Context;
        BYTE Payload[256];
        HRESULT hr;

        RtlFillMemory(&Payload[0], sizeof(Payload), 0x5A);

        CHECK_HR(LmqMakeRfc4122Key(&Key));
        CHECK_HR(LmqInitHMACEx(&Key, FALSE, &Context));

        //
        // Keep the key private. The context serves the repeated calls.
        // Send the authentication value with the payload, never the key.
        //

        hr = LmqComputeHMACEx(&Payload[0], sizeof(Payload), &Context, &Hmac);

        if (SUCCEEDED(hr))
        {
            hr = LmqVerifyHMACEx(&Payload[0], sizeof(Payload), &Context, &Hmac);
        }

        if (SUCCEEDED(hr))
        {
            //
            // A changed payload must be rejected.
            //

            Payload[0] ^= 1;

            if (SUCCEEDED(LmqVerifyHMACEx(&Payload[0], sizeof(Payload), &Context, &Hmac)))
            {
                hr = E_UNEXPECTED;
            }
        }

        //
        // Destroy the context and erase the key on every path.
        //

        CHECK_HR(LmqDestroyHMACEx(&Context));
        CHECK_HR(LmqEraseKey(&Key));
        CHECK_HR(hr);

        return S_OK;
    }

Comparing Values in Constant Time
=================================

``LmqAreEqualHMACs()`` compares two authentication values. The comparison
takes the same time for all values, so its duration does not reveal how
many bytes matched. ``LmqVerifyHMAC()`` and ``LmqVerifyHMACEx()`` compare
with the same guarantee. Use ``LmqAreEqualHMACs()`` when the application
holds both values, for example a value it computed and the same value
decoded from text, as the Base64 round trip below does.
``LmqAreEqualHashes()`` compares two ``LMQ_HASH``
values from ``LmqBytesToHash()``, the non-cryptographic 128-bit hash that
detects accidental changes. In C++, the ``==`` and ``!=`` operators of
``LMQ_HASH`` and ``LMQ_HMAC`` call these functions; C code calls the
functions.

.. code:: cpp

    HRESULT
    CompareRecords (
        VOID
        )
    {
        const CHAR Record[] = "Order 1042: 3 x widget, ship 2026-11-07";
        const CHAR Changed[] = "Order 1042: 4 x widget, ship 2026-11-07";
        LMQ_HASH RecordHash;
        LMQ_HASH SameHash;
        LMQ_HASH ChangedHash;

        CHECK_HR(LmqBytesToHash(&Record[0], sizeof(Record), &RecordHash));
        CHECK_HR(LmqBytesToHash(&Record[0], sizeof(Record), &SameHash));
        CHECK_HR(LmqBytesToHash(&Changed[0], sizeof(Changed), &ChangedHash));

        PrintValue("LmqBytesToHash, record:", &RecordHash);
        PrintValue("LmqBytesToHash, changed record:", &ChangedHash);

        if (!LmqAreEqualHashes(&RecordHash, &SameHash) ||
            LmqAreEqualHashes(&RecordHash, &ChangedHash))
        {
            return E_UNEXPECTED;
        }

        return S_OK;
    }

Text Forms
==========

An ``LMQ_KEY`` has the layout of a GUID, and ``AsGuid`` gives that view.
``LmqGuidToStringW()`` writes the form
``xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx`` with lowercase hexadecimal digits:
37 characters, the null terminator included. ``LmqGuidToBracedStringW()``
writes the same form in braces: 39 characters. Supply buffers of those
capacities. ``REFGUID`` is a reference in C++ and a pointer in C, so C code
passes ``&Key.AsGuid``. The GUID text shows the first three fields in
display order, so it differs from the hexadecimal text of the same bytes in
memory order.

``LmqAreEqualStringGuidsW()`` compares two GUID strings and ignores the
case of the letters and an opening brace. It reads 37 characters when a
string starts with a brace and 36 characters otherwise, and it does not
read the closing brace or the terminator. It does not validate the
characters: two strings that are not well-formed GUIDs can compare equal.
Validate the syntax and length of untrusted text before the call.

Base64 serves text protocols. ``LmqBytesToBase64()`` writes a counted byte
sequence with padding and without a null terminator. On input, the size
variable holds the capacity of the output buffer; on output, it holds the
number of bytes written. The ``LmqInputSizeToBase64BufferSize(Count)``
macro gives the needed capacity. When the buffer is too small, the function
returns ``HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER)``, sets the variable
to the needed size, and does not write to the buffer, so a capacity of zero
queries the size. For a C string, allocate one extra byte and write a null
terminator after the returned size.

``LmqBase64ToBytes()`` decodes text of a given size, without a null
terminator in that size, into a buffer of at least
``LmqBase64BufferSizeToMaxOutputSize(EncodedSize)`` bytes. It reports a
small buffer and the exact decoded size the same way. Text that is not
valid Base64 returns ``E_INVALIDARG``; the variable then holds the number
of bytes decoded before the invalid character, and the output must be
discarded.

.. code:: cpp

    HRESULT
    ConvertToText (
        PCLMQ_KEY Key,
        PCLMQ_HMAC Hmac
        )
    {
        WCHAR Plain[37];
        WCHAR Braced[39];
        CHAR Encoded[LmqInputSizeToBase64BufferSize(sizeof(LMQ_HMAC))];
        BYTE Decoded[LmqBase64BufferSizeToMaxOutputSize(sizeof(Encoded))];
        SIZE_T EncodedSize;
        SIZE_T DecodedSize;
        LMQ_HMAC Received;
        HRESULT hr;
        int Width;

        //
        // REFGUID is a pointer in C.
        //

        LmqGuidToStringW(&Key->AsGuid, &Plain[0]);
        LmqGuidToBracedStringW(&Key->AsGuid, &Braced[0]);

        printf("%-36s %ls\n", "LmqGuidToStringW, the random key:", &Plain[0]);
        printf("%-36s %ls\n", "LmqGuidToBracedStringW:", &Braced[0]);

        //
        // The compare ignores the braces and the case of the letters.
        //

        if (!LmqAreEqualStringGuidsW(&Plain[0], &Braced[0]) ||
            !LmqAreEqualStringGuidsW(L"{0f8fad5b-d9cb-469f-a165-70867728950e}",
                                     L"0F8FAD5B-D9CB-469F-A165-70867728950E"))
        {
            return E_UNEXPECTED;
        }

        //
        // A capacity of zero queries the size.
        //

        EncodedSize = 0;

        hr = LmqBytesToBase64(Hmac, sizeof(LMQ_HMAC), &Encoded[0], &EncodedSize);

        if ((hr != HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER)) ||
            (EncodedSize != sizeof(Encoded)))
        {
            return E_UNEXPECTED;
        }

        EncodedSize = sizeof(Encoded);

        CHECK_HR(LmqBytesToBase64(Hmac, sizeof(LMQ_HMAC), &Encoded[0], &EncodedSize));

        //
        // The output is counted, without a null terminator: print it with
        // its size. The decoder takes the same count.
        //

        CHECK_HR(SizeTToInt(EncodedSize, &Width));

        printf("%-36s %.*s\n", "LmqBytesToBase64, the HMAC:", Width, &Encoded[0]);

        DecodedSize = sizeof(Decoded);

        CHECK_HR(LmqBase64ToBytes(&Encoded[0], EncodedSize, &Decoded[0], &DecodedSize));

        if (DecodedSize != sizeof(Received))
        {
            return E_UNEXPECTED;
        }

        RtlCopyMemory(&Received, &Decoded[0], sizeof(Received));

        if (!LmqAreEqualHMACs(Hmac, &Received))
        {
            return E_UNEXPECTED;
        }

        return S_OK;
    }

Authenticated Messages on a Channel
===================================

``MiniChatHMAC`` is a chat between two instances over an ``ipc://``
transport. Each instance derives the key from a shared password with
``LmqStringToKeyA()`` and protects it. For each line of text, the sender
computes the authentication value of the payload and posts a message with
two frames: frame 0 holds the 16-byte ``LMQ_HMAC``, and frame 1 holds the
payload. The receiver checks the frame count and the size of frame 0,
verifies the payload against frame 0, and only then uses the payload. A
message that fails the check still belongs to the receiver: dispose of it.
See :doc:`messaging` for channels, queues, and transports, and
:doc:`../api/messaging` for the ownership rules of messages.

The sender keeps the protected key in a static variable and passes it with
``IsProtectedKey`` set to ``TRUE``. A message that was not posted still
belongs to the caller: destroy it with ``LmqDestroyUnpostedMessage()``.
After a successful post, the channel owns the message and sets the handle
to null.

.. code:: cpp

    #include <api-lwmq-hash.h>
    #include <api-lwmq-messaging.h>

    static LMQ_KEY g_HmacKey; // Protected at rest.

    HRESULT
    PostAuthenticatedMessage (
        LMQ_SENDQUEUE SendQueue,
        PCVOID Payload,
        SIZE_T PayloadSizeBytes
        )
    {
        LMQ_HMAC Hmac;
        LMQ_MESSAGE Message;
        HRESULT hr;

        CHECK_HR(LmqComputeHMAC(Payload, PayloadSizeBytes, &g_HmacKey, TRUE, &Hmac));
        CHECK_HR(LmqCreateMessage(2, &Message));

        //
        // By convention for this application, frame 0 holds the
        // authentication value and frame 1 holds the payload.
        //

        hr = LmqAppendFrame(Message, &Hmac, sizeof(Hmac), LMQ_TIMESTAMP_NONE);

        if (SUCCEEDED(hr))
        {
            hr = LmqAppendFrame(Message, Payload, PayloadSizeBytes, LMQ_TIMESTAMP_NONE);
        }

        if (SUCCEEDED(hr))
        {
            hr = LmqPostMessage(SendQueue, &Message, 0);
        }

        if (FAILED(hr))
        {
            //
            // A message that was never posted must be destroyed.
            //

            CHECK_HR(LmqDestroyUnpostedMessage(&Message));
        }

        return hr;
    }

The receiver verifies before it uses the payload. ``LmqGetFrameData()``
returns a pointer to data that the message owns, so the message stays
alive until the data is no longer needed, and the function disposes of the
message on every path.

.. code:: cpp

    HRESULT
    ReceiveAuthenticatedMessage (
        LMQ_CHANNEL Channel
        )
    {
        LMQ_MESSAGE Message;
        USHORT FrameCount;
        PCLMQ_HMAC Hmac = NULL;
        PCVOID Data = NULL;
        UINT64 HmacSize = 0;
        UINT64 DataSize = 0;
        HRESULT hr;
        HRESULT Disposed;

        CHECK_HR(LmqReceiveMessage(Channel, INFINITE, &FrameCount, NULL, &Message));

        hr = (FrameCount == 2) ? S_OK : E_FAIL;

        if (SUCCEEDED(hr))
        {
            hr = LmqGetFrameData(Message, 0, PPCVOID(&Hmac), &HmacSize, NULL, NULL);
        }

        if (SUCCEEDED(hr) && (HmacSize != sizeof(LMQ_HMAC)))
        {
            hr = E_FAIL;
        }

        if (SUCCEEDED(hr))
        {
            hr = LmqGetFrameData(Message, 1, &Data, &DataSize, NULL, NULL);
        }

        if (SUCCEEDED(hr))
        {
            //
            // A changed payload, or a peer with another key, fails with
            // HRESULT_FROM_NT(STATUS_INVALID_SIGNATURE).
            //

            hr = LmqVerifyHMAC(Data, DataSize, &g_HmacKey, TRUE, Hmac);
        }

        if (SUCCEEDED(hr))
        {
            //
            // The payload is authentic: use Data for DataSize bytes here.
            //
        }

        //
        // The message belongs to this function on every path.
        //

        Disposed = LmqDisposeReceivedMessage(&Message);

        if (SUCCEEDED(hr))
        {
            hr = Disposed;
        }

        return hr;
    }

The complete sequence creates the channel, adds a transport and a send
queue, opens the channel, exchanges one message, then closes and destroys
the channel. The ``ipc://`` descriptor must be the same in both instances;
the server creates the endpoint, the client opens it, and either instance
can start first. The sample opens the channel as a server and, when that
fails, as a client, so it takes no command-line option; a server open can
fail for other reasons, so the function below takes the role as a parameter
instead. The 64 KiB transport buffer bounds each encoded message, frames and
metadata included.

.. code:: cpp

    HRESULT
    RunAuthenticatedChat (
        PCSTR Password,
        LMQ_CHANNELROLE Role
        )
    {
        LMQ_CHANNEL Channel;
        LMQ_SENDQUEUE SendQueue;
        HRESULT hr;

        CHECK_HR(LmqInitialize(LMQ_CURRENT_API_VERSION));

        //
        // Both instances derive the key from the same password with the
        // same function, then protect it. Do not store the password in
        // the code.
        //

        CHECK_HR(LmqStringToKeyA(Password, 256, &g_HmacKey));
        CHECK_HR(LmqProtectKey(&g_HmacKey));

        //
        // A bidirectional 1:1 channel with one transport and one send
        // queue.
        //

        CHECK_HR(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE, &Channel));

        CHECK_HR(LmqAddTransport(Channel,
                                 L"ipc://MiniChatHMAC-v1",
                                 64 * 1024,
                                 4,
                                 4,
                                 LMQ_TRANSPORTCREATIONFLAGS_SENDRECEIVE,
                                 NULL));

        CHECK_HR(LmqAddSendQueue(Channel,
                                 LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                                 LMQ_SENDQUEUEPRIORITY_NORMAL,
                                 LMQ_QUEUECAPACITY_UNBOUNDED,
                                 &SendQueue));

        CHECK_HR(LmqOpenChannel(Channel,
                                Role,
                                LMQ_RECEIVEQUEUETYPE_MONOCONSUMER_UNBOUNDED,
                                LMQ_QUEUECAPACITY_UNBOUNDED));

        //
        // Send a greeting of five UTF-16 characters and wait for the
        // greeting of the peer.
        //

        hr = PostAuthenticatedMessage(SendQueue, L"Hello", 10);

        if (SUCCEEDED(hr))
        {
            hr = ReceiveAuthenticatedMessage(Channel);
        }

        //
        // Wait up to one second for queued sends, then close and destroy
        // the channel, shut the component down, and erase the key. Run
        // these calls on every path once the channel exists.
        //

        CHECK_HR(LmqCloseChannel(Channel, 1000));
        CHECK_HR(LmqDestroyChannel(&Channel));
        CHECK_HR(LmqTerminate());
        CHECK_HR(LmqEraseKey(&g_HmacKey));
        CHECK_HR(hr);

        return S_OK;
    }

.. _run-authentication-samples:

Running the Samples
===================

Build the samples as :doc:`samples` describes. The build places each
program in ``bin\<Name>\x64\Release`` under the samples folder.

- ``KeyProtection`` runs every step of this page except the prepared context
  and the channel. It prints the keys, the protected and unprotected forms,
  the authentication values, the hashes, and the text forms. ``-name TEXT``
  selects the text of the derived lookup key; the default is
  ``orders/2026/11/07``. ``-help`` or ``-?`` prints the usage. The program
  returns a nonzero exit code on failure.
- ``AuthenticatedPayload`` takes no arguments. It prints
  ``Authentication succeeded.`` and ``Modified payload rejected.``, and
  returns a nonzero exit code on failure.
- ``MiniChatHMAC`` needs two instances under the same Windows account at
  medium integrity or higher; see :doc:`../transports/ipc` and
  :doc:`permissions`. Type
  a line in one instance: the other instance verifies it and prints it.
  Both instances derive the key from the same password, so every line
  passes the check; an instance that receives a message that fails the
  check reports the error and exits.

Rules to Keep
=============

- Derive shared keys with the same function on every peer, and distribute
  them in the application protocol. Generate unique keys and secrets with
  ``LmqMakeRfc4122Key()``.
- Keep a key protected while it rests in memory, and keep the protected
  form inside the process. Erase every copy, the protected copy included,
  when the key is no longer needed.
- Send the authentication value with the data, never the key. Verify
  before using received data, and dispose of a message that fails the
  check.
- The LwMQ HMAC detects accidental and casual changes between peers that
  share a key. For standard cryptographic authentication, use a
  cryptographic API such as Windows CNG.
- Base64 output is counted and has no null terminator. GUID string
  comparison does not validate its input.

.. seealso::

   * :ref:`transport-certificates`
     for configuring transport-level peer validation.
