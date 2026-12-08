/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    KeyProtection.cpp

Abstract:

    Key derivation, in-memory key protection, value comparison, and text encoding.

Prerequisites:

    Install the LwMQ SDK and WIL headers before building.
    Set LMQ_WIL_INCLUDE to the folder that contains
    wil\result.h. Restart Visual Studio after you set the
    SDK and WIL environment variables. See the build
    instructions in docs/guide/samples.rst in this repository.

Author:

    Axel Rietschin (08-Nov-2026)

Environment:

    User Mode.

--*/

#include <api-lwmq-samples-common.h>

#include <api-lwmq-hash.h>

VOID
PrintValue (
    _In_ PCSTR Label,
    _In_reads_bytes_(sizeof(LMQ_KEY)) PCVOID Value
    )

/*++

Routine Description:

    Prints a 16-byte key, hash, HMAC, or entropy value in hexadecimal.

Arguments:

    Label - Supplies the display label.

    Value - Supplies the 16 bytes to print.

--*/

{
    CHAR Hex[(sizeof(LMQ_KEY) * 2) + 1]{};

    LmqBytesToHexStringA(Value,
                         sizeof(LMQ_KEY),
                         &Hex[0]);

    printf("%-36s %s\n",
           Label,
           &Hex[0]);
}

VOID
PrintUsage (
    VOID
)

/*++

Routine Description:

    Prints the command-line options.

--*/

{
    printf("Usage: KeyProtection [-name TEXT]\n\n"
           "  -name TEXT  Derives the lookup key from TEXT. The default is orders/2026/11/07.\n"
           "  -help, -?   Prints this text.\n");
}

int
wmain (
    int Argc,
    WCHAR* Argv[]
    )
{
    printf("\nKeyProtection 1.0 - LwMQ Key Protection and Encoding Demo.\n\n");

    PCWSTR Name{ L"orders/2026/11/07" };
    int Index{ 1 };

    while (Index < Argc)
    {
        if ((CompareStringOrdinal(Argv[Index],
                                  -1,
                                  L"-name",
                                  -1,
                                  FALSE) == CSTR_EQUAL) &&
            ((Index + 1) < Argc) &&
            (Argv[Index + 1][0] != L'\0'))
        {
            Name = Argv[Index + 1];
            Index += 2;
        }
        else
        {
            const bool Help{ (CompareStringOrdinal(Argv[Index],
                                                   -1,
                                                   L"-help",
                                                   -1,
                                                   FALSE) == CSTR_EQUAL) ||
                             (CompareStringOrdinal(Argv[Index],
                                                   -1,
                                                   L"-?",
                                                   -1,
                                                   FALSE) == CSTR_EQUAL) };

            PrintUsage();

            return Help ? 0 : 1;
        }
    }

    //
    // Key derivation. A key from text or from bytes is a non-cryptographic
    // 128-bit hash: the same input always gives the same key, and different
    // inputs can give the same key. An RFC 4122 key has 122 random bits.
    // LmqMakeEntropy() takes 16 bytes from the system random number generator.
    //

    const CHAR Record[]{ "Order 1042: 3 x widget, ship 2026-11-07" };
    LMQ_KEY NameKey{};
    LMQ_KEY RecordKey{};
    LMQ_KEY Secret{};
    LMQ_ENTROPY Entropy{};

    //
    // The maximum length is a limit, not the length. A Windows command line has at most 32,767 characters.
    //

    CHECK(LmqStringToKeyW(Name,
                          32'768,
                          &NameKey));

    CHECK(LmqBytesToKey(&Record[0],
                        sizeof(Record),
                        &RecordKey));

    CHECK(LmqMakeRfc4122Key(&Secret));
    CHECK(LmqMakeEntropy(&Entropy));

    printf("Text:   %ls\nRecord: %s\n\n",
           Name,
           &Record[0]);

    PrintValue("LmqStringToKeyW, key from the text:",
               &NameKey);

    PrintValue("LmqBytesToKey, key from the record:",
               &RecordKey);

    PrintValue("LmqMakeRfc4122Key, random key:",
               &Secret);

    PrintValue("LmqMakeEntropy, random bytes:",
               &Entropy);

    //
    // An LMQ_KEY has the layout of a GUID. The text forms have lowercase
    // hexadecimal digits, with or without braces. The GUID text shows the
    // first three fields in display order; the hexadecimal text above is
    // in memory order. The compare ignores the braces and the case of the
    // letters. It does not validate the text: check the syntax of untrusted
    // text before the call.
    //

    WCHAR Plain[37]{};
    WCHAR Braced[39]{};

    LmqGuidToStringW(Secret.AsGuid,
                     &Plain[0]);

    LmqGuidToBracedStringW(Secret.AsGuid,
                           &Braced[0]);

    printf("\n%-36s %ls\n%-36s %ls\n",
           "LmqGuidToStringW, the random key:",
           &Plain[0],
           "LmqGuidToBracedStringW:",
           &Braced[0]);

    if (!LmqAreEqualStringGuidsW(&Plain[0],
                                 &Braced[0]) ||
        !LmqAreEqualStringGuidsW(L"{0f8fad5b-d9cb-469f-a165-70867728950e}",
                                 L"0F8FAD5B-D9CB-469F-A165-70867728950E") ||
        LmqAreEqualStringGuidsW(L"0f8fad5b-d9cb-469f-a165-70867728950e",
                                L"{0f8fad5b-d9cb-469f-a165-70867728950f}"))
    {
        PRINT_HR(E_UNEXPECTED);

        return 1;
    }

    printf("LmqAreEqualStringGuidsW ignores the braces and the case of the letters.\n");

    //
    // Protect the secret key where it rests in memory. Only this process
    // instance can unprotect it: do not store or send the protected form.
    // The HMAC functions accept the protected key when IsProtectedKey is
    // TRUE. They unprotect and erase their own copy.
    //

    CHECK(LmqProtectKey(&Secret));

    LMQ_HMAC Expected{};

    CHECK(LmqComputeHMAC(&Record[0],
                         sizeof(Record),
                         &Secret,
                         TRUE,
                         &Expected));

    //
    // For a function that needs the clear key: copy the protected key,
    // unprotect the copy in place (the same address twice), use the copy,
    // then erase it. The protected key stays at rest.
    //

    LMQ_KEY Copy{ Secret };
    LMQ_HMAC Computed{};

    CHECK(LmqUnprotectKey(&Copy,
                          &Copy));

    printf("\n");

    PrintValue("LmqProtectKey, protected in place:",
               &Secret);

    PrintValue("LmqUnprotectKey, unprotected copy:",
               &Copy);

    CHECK(LmqComputeHMAC(&Record[0],
                         sizeof(Record),
                         &Copy,
                         FALSE,
                         &Computed));

    CHECK(LmqEraseKey(&Copy));

    PrintValue("LmqEraseKey, erased copy:",
               &Copy);

    PrintValue("LmqComputeHMAC, protected key:",
               &Expected);

    PrintValue("LmqComputeHMAC, unprotected copy:",
               &Computed);

    //
    // LmqAreEqualHMACs() compares two values in constant time. In C++, the
    // == and != operators of LMQ_HMAC and LMQ_HASH call the compare
    // functions. C code calls the functions.
    //

    if (!LmqAreEqualHMACs(&Expected,
                          &Computed) || (Expected != Computed))
    {
        PRINT_HR(E_UNEXPECTED);

        return 1;
    }

    printf("LmqAreEqualHMACs: the protected key and the unprotected copy give the same HMAC.\n");

    //
    // The LwMQ HMAC is a construction specific to LwMQ. It is not a standard
    // HMAC. It detects accidental and casual changes to data that peers with
    // the same key exchange. It does not resist a determined forger. For
    // standard authentication, use a cryptographic API such as Windows CNG.
    //

    printf("The LwMQ HMAC is specific to LwMQ. It is not a standard HMAC: it detects accidental\n"
           "and casual changes, not a determined forger. Use Windows CNG for standard authentication.\n");

    //
    // A changed record gives a different hash and a different HMAC.
    //

    const CHAR Changed[]{ "Order 1042: 4 x widget, ship 2026-11-07" };
    LMQ_HASH RecordHash{};
    LMQ_HASH SameHash{};
    LMQ_HASH ChangedHash{};
    LMQ_HMAC ChangedHmac{};

    CHECK(LmqBytesToHash(&Record[0],
                         sizeof(Record),
                         &RecordHash));

    CHECK(LmqBytesToHash(&Record[0],
                         sizeof(Record),
                         &SameHash));

    CHECK(LmqBytesToHash(&Changed[0],
                         sizeof(Changed),
                         &ChangedHash));

    CHECK(LmqComputeHMAC(&Changed[0],
                         sizeof(Changed),
                         &Secret,
                         TRUE,
                         &ChangedHmac));

    printf("\nChanged record: %s\n\n",
           &Changed[0]);

    PrintValue("LmqBytesToHash, record:",
               &RecordHash);

    PrintValue("LmqBytesToHash, changed record:",
               &ChangedHash);

    PrintValue("LmqComputeHMAC, changed record:",
               &ChangedHmac);

    if (!LmqAreEqualHashes(&RecordHash,
                           &SameHash) ||
        (RecordHash != SameHash) ||
        LmqAreEqualHashes(&RecordHash,
                          &ChangedHash) ||
        (RecordHash == ChangedHash) ||
        LmqAreEqualHMACs(&Expected,
                         &ChangedHmac) ||
        (Expected == ChangedHmac))
    {
        PRINT_HR(E_UNEXPECTED);

        return 1;
    }

    printf("LmqAreEqualHashes: equal for the same data, different for the changed record.\n");

    //
    // Base64 for text protocols. The output is a counted byte sequence
    // without a null terminator. A capacity of zero queries the size: the
    // function returns ERROR_INSUFFICIENT_BUFFER and the needed size, and
    // does not write to the buffer. LmqInputSizeToBase64BufferSize()
    // computes the same size. For a C string, add one byte to the buffer
    // and write a null terminator after the returned size.
    //

    CHAR Encoded[LmqInputSizeToBase64BufferSize(sizeof(LMQ_HMAC))]{};
    SIZE_T EncodedSize{};

    const HRESULT EncodeQuery{ LOG_IF_FAILED(LmqBytesToBase64(&Expected,
                                                              sizeof(Expected),
                                                              &Encoded[0],
                                                              &EncodedSize)) };

    if ((EncodeQuery != HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER)) || (EncodedSize != sizeof(Encoded)))
    {
        PRINT_HR(E_UNEXPECTED);

        return 1;
    }

    printf("\nLmqBytesToBase64 with a capacity of 0: ERROR_INSUFFICIENT_BUFFER, %zu bytes needed for %zu bytes.\n",
           EncodedSize,
           sizeof(Expected));

    EncodedSize = sizeof(Encoded);

    CHECK(LmqBytesToBase64(&Expected,
                           sizeof(Expected),
                           &Encoded[0],
                           &EncodedSize));

    int Width{};

    CHECK(SizeTToInt(EncodedSize,
                     &Width));

    printf("%-36s %.*s\n",
           "LmqBytesToBase64, the HMAC:",
           Width,
           &Encoded[0]);

    //
    // The decoder reports the exact decoded size the same way. Before the
    // padding is known, LmqBase64BufferSizeToMaxOutputSize() gives the
    // maximum output size.
    //

    BYTE Decoded[LmqBase64BufferSizeToMaxOutputSize(sizeof(Encoded))]{};
    SIZE_T DecodedSize{};

    const HRESULT DecodeQuery{ LOG_IF_FAILED(LmqBase64ToBytes(&Encoded[0],
                                                              EncodedSize,
                                                              &Decoded[0],
                                                              &DecodedSize)) };

    if ((DecodeQuery != HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER)) || (DecodedSize != sizeof(LMQ_HMAC)))
    {
        PRINT_HR(E_UNEXPECTED);

        return 1;
    }

    printf("LmqBase64ToBytes with a capacity of 0: ERROR_INSUFFICIENT_BUFFER, %zu bytes needed.\n",
           DecodedSize);

    DecodedSize = sizeof(Decoded);

    CHECK(LmqBase64ToBytes(&Encoded[0],
                           EncodedSize,
                           &Decoded[0],
                           &DecodedSize));

    LMQ_HMAC Received{};

    if (DecodedSize != sizeof(Received))
    {
        PRINT_HR(E_UNEXPECTED);

        return 1;
    }

    RtlCopyMemory(&Received,
                  &Decoded[0],
                  sizeof(Received));

    if (!LmqAreEqualHMACs(&Expected,
                          &Received))
    {
        PRINT_HR(E_UNEXPECTED);

        return 1;
    }

    printf("LmqBase64ToBytes: %zu bytes, equal to the HMAC.\n",
           DecodedSize);

    //
    // Erase every copy of a key, the protected copy included, when the
    // application no longer needs it.
    //

    CHECK(LmqEraseKey(&Secret));

    return 0;
}
