// SPDX-License-Identifier: MIT
namespace LwMQ.Interop;

/// <summary>Checked equivalents of public C sizing/cast helpers.</summary>
public static class NativeHelpers
{
    /// <summary>Base64 encoded capacity without a terminator; raises on overflow.</summary>
    public static nuint LmqInputSizeToBase64BufferSize(nuint size) => checked(((size + 2) / 3) * 4);
    /// <summary>Maximum decoded Base64 output capacity; raises on overflow.</summary>
    public static nuint LmqBase64BufferSizeToMaxOutputSize(nuint size) => checked(size * 3) / 4;
    /// <summary>Unsafe identity cast, with no blob validation or ownership change.</summary>
    public static nint LmqPointerToCompressedData(nint address) => address;
}
