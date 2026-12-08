/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    lwmq-wire.h

Abstract:

    The LwMQ wire formats that a POSIX peer needs to exchange messages
    with an LwMQ endpoint on Windows: the message encoding inside a
    transport buffer, the preamble and frame header of the stream
    transports (tcp://, hvsocket://), and the trailer of the datagram
    transport (udp://).

    This header is a sample of interoperability. It is plain
    C99 with explicit byte operations, and depends on the C library only.
    The layouts are specified in docs/transports/wire-format.rst and
    docs/transports/transport-protocols.rst in this repository.

Author:

    Axel Rietschin (16-Nov-2026)

Environment:

    POSIX.

--*/

#ifndef LWMQ_WIRE_H
#define LWMQ_WIRE_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

//
// Stream transports. Both ends send a 16-byte preamble when the connection is
// established. An 8-byte header then precedes each transport buffer.
//

#define LMQW_TCP_PREAMBLE_MAGIC         "LwTP"
#define LMQW_TCP_FRAME_MAGIC            "LwTF"
#define LMQW_HVSOCKET_PREAMBLE_MAGIC    "LwHP"
#define LMQW_HVSOCKET_FRAME_MAGIC       "LwHF"

#define LMQW_STREAM_VERSION             1
#define LMQW_STREAM_FLAG_CAN_SEND       0x0001
#define LMQW_STREAM_FLAG_CAN_RECEIVE    0x0002

#define LMQW_STREAM_PREAMBLE_SIZE       16
#define LMQW_STREAM_FRAME_HEADER_SIZE   8

//
// Datagram transport. A datagram is a transport buffer followed by a 16-byte
// trailer. A control datagram is a trailer alone.
//

#define LMQW_UDP_MAGIC                  "LwUD"
#define LMQW_UDP_VERSION                2

#define LMQW_UDP_KIND_DATA              1
#define LMQW_UDP_KIND_HELLO             2
#define LMQW_UDP_KIND_HELLO_ACK         3
#define LMQW_UDP_KIND_HEARTBEAT         4
#define LMQW_UDP_KIND_BYE               5

#define LMQW_UDP_TRAILER_SIZE           16

//
// Message encoding. The low two bits of a segment header are its type, bit 2
// tells that a timestamp follows the size or count field.
//

#define LMQW_SEGMENT_SINGLE_FRAME       0
#define LMQW_SEGMENT_MESSAGE_HEADER     1
#define LMQW_SEGMENT_DATA_FRAME         2
#define LMQW_SEGMENT_CONTROL            3

#define LMQW_SEGMENT_HAS_TIMESTAMP      0x04

#define LMQW_MAX_FRAME_COUNT            65535

//
// The results of LmqwDecodeMessage().
//

#define LMQW_DECODE_MESSAGE             1       // A message was decoded
#define LMQW_DECODE_SKIPPED             0       // A control segment was skipped
#define LMQW_DECODE_MALFORMED           (-1)    // The buffer is malformed
#define LMQW_DECODE_TOO_MANY_FRAMES     (-2)    // The message has more frames than the caller accepts

//
// A frame of a message. The timestamp is application metadata in Windows NT
// time (100 ns units since January 1, 1601 UTC), or zero for none. A decoded
// frame points into the transport buffer it came from.
//

typedef struct _LMQW_FRAME
{
    const uint8_t* Data;
    uint64_t Size;
    uint64_t Timestamp;
}
LMQW_FRAME;

typedef struct _LMQW_STREAM_PREAMBLE
{
    uint16_t Version;
    uint16_t Flags;
    uint32_t BufferSizeBytes;
}
LMQW_STREAM_PREAMBLE;

typedef struct _LMQW_UDP_TRAILER
{
    uint8_t Version;
    uint8_t Kind;
    uint32_t SessionId;
    uint32_t Sequence;
}
LMQW_UDP_TRAILER;

static inline
void
LmqwPutLe (
    uint8_t* Destination,
    uint64_t Value,
    size_t ByteCount
    )

/*++

Routine Description:

    Writes an unsigned integer in little-endian order.

Arguments:

    Destination - Receives the destination buffer.

    Value       - Supplies the unsigned integer to encode.

    ByteCount   - Supplies the width of the integer field in bytes.

--*/

{
    for (size_t Index = 0; Index < ByteCount; Index++)
    {
        Destination[Index] = (uint8_t)(Value >> (8 * Index));
    }
}

static inline
uint64_t
LmqwGetLe (
    const uint8_t* Source,
    size_t ByteCount
    )

/*++

Routine Description:

    Reads an unsigned integer in little-endian order.

Arguments:

    Source    - Supplies the source bytes.

    ByteCount - Supplies the width of the integer field in bytes.

Return Value:

    uint64_t

    The decoded unsigned integer.

--*/

{
    uint64_t Value = 0;

    for (size_t Index = 0; Index < ByteCount; Index++)
    {
        Value |= ((uint64_t)Source[Index]) << (8 * Index);
    }

    return Value;
}

static inline
size_t
LmqwSizeofVariable (
    uint64_t Value
    )

/*++

Routine Description:

    Computes the smallest integer field that can hold a value.

Arguments:

    Value - Supplies the value associated with the operation.

Return Value:

    size_t

    The required number of bytes, from one through eight.

--*/

{
    size_t ByteCount = 1;

    while ((Value >>= 8) != 0)
    {
        ByteCount++;
    }

    return ByteCount;
}

static inline
uint64_t
LmqwTimestampFromUnixTime (
    uint64_t Seconds,
    uint32_t Nanoseconds
    )

/*++

Routine Description:

    Converts a POSIX timestamp to the wire timestamp format.

Arguments:

    Seconds     - Supplies the seconds since the POSIX epoch.

    Nanoseconds - Supplies the fractional part of the POSIX timestamp in
                  nanoseconds.

Return Value:

    uint64_t

    The timestamp in 100-nanosecond intervals since the FILETIME epoch.

--*/

{
    return ((Seconds + 11644473600ULL) * 10000000ULL) + (Nanoseconds / 100);
}

static inline
void
LmqwWriteStreamPreamble (
    uint8_t* Destination,
    const char* Magic,
    uint16_t Flags,
    uint32_t BufferSizeBytes
    )

/*++

Routine Description:

    Encodes the stream preamble for transmission.

Arguments:

    Destination     - Receives the storage for the 16-byte stream preamble.

    Magic           - Supplies the four-byte protocol signature.

    Flags           - Supplies the flags encoded in the preamble.

    BufferSizeBytes - Supplies the transport buffer size in bytes.

--*/

{
    memcpy(Destination,
           Magic,
           4);

    LmqwPutLe(Destination + 4,
              LMQW_STREAM_VERSION,
              2);

    LmqwPutLe(Destination + 6,
              Flags,
              2);

    LmqwPutLe(Destination + 8,
              BufferSizeBytes,
              4);

    LmqwPutLe(Destination + 12,
              0,
              4);
}

static inline
int
LmqwReadStreamPreamble (
    const uint8_t* Source,
    const char* Magic,
    LMQW_STREAM_PREAMBLE* Preamble
    )

/*++

Routine Description:

    Validates and decodes a peer's stream preamble.

Arguments:

    Source   - Supplies the 16-byte stream preamble.

    Magic    - Supplies the four-byte protocol signature.

    Preamble - Receives the decoded stream preamble.

Return Value:

    int

    1 for a valid preamble or 0 otherwise.

--*/

{
    Preamble->Version = (uint16_t)LmqwGetLe(Source + 4,
                                            2);

    Preamble->Flags = (uint16_t)LmqwGetLe(Source + 6,
                                          2);

    Preamble->BufferSizeBytes = (uint32_t)LmqwGetLe(Source + 8,
                                                    4);

    return (memcmp(Source,
                   Magic,
                   4) == 0) &&
           (Preamble->Version == LMQW_STREAM_VERSION) &&
           (Preamble->BufferSizeBytes != 0);
}

static inline
void
LmqwWriteStreamFrameHeader (
    uint8_t* Destination,
    const char* Magic,
    uint32_t PayloadSizeBytes
    )

/*++

Routine Description:

    Encodes the stream frame header preceding a transport buffer.

Arguments:

    Destination      - Receives the storage for the 8-byte stream frame
                       header.

    Magic            - Supplies the four-byte protocol signature.

    PayloadSizeBytes - Supplies the transport payload size in bytes.

--*/

{
    memcpy(Destination,
           Magic,
           4);

    LmqwPutLe(Destination + 4,
              PayloadSizeBytes,
              4);
}

static inline
int
LmqwReadStreamFrameHeader (
    const uint8_t* Source,
    const char* Magic,
    uint32_t* PayloadSizeBytes
    )

/*++

Routine Description:

    Validates a stream frame header and extracts the nonzero payload size.

Arguments:

    Source           - Supplies the 8-byte stream frame header.

    Magic            - Supplies the four-byte protocol signature.

    PayloadSizeBytes - Receives the transport payload size in bytes.

Return Value:

    int

    1 for a valid frame header or 0 otherwise.

--*/

{
    *PayloadSizeBytes = (uint32_t)LmqwGetLe(Source + 4,
                                            4);

    return (memcmp(Source,
                   Magic,
                   4) == 0) && (*PayloadSizeBytes != 0);
}

static inline
void
LmqwWriteUdpTrailer (
    uint8_t* Destination,
    uint8_t Kind,
    uint32_t SessionId,
    uint32_t Sequence
    )

/*++

Routine Description:

    Encodes the control fields that follow the UDP payload.

Arguments:

    Destination - Receives the storage for the UDP trailer.

    Kind        - Supplies the transport or control message kind.

    SessionId   - Supplies the sender's UDP session identifier.

    Sequence    - Supplies the message sequence number.

--*/

{
    memcpy(Destination,
           LMQW_UDP_MAGIC,
           4);

    Destination[4] = LMQW_UDP_VERSION;
    Destination[5] = Kind;
    Destination[6] = 0;
    Destination[7] = 0;

    LmqwPutLe(Destination + 8,
              SessionId,
              4);

    LmqwPutLe(Destination + 12,
              Sequence,
              4);
}

static inline
int
LmqwReadUdpTrailer (
    const uint8_t* Datagram,
    size_t DatagramSizeBytes,
    LMQW_UDP_TRAILER* Trailer
    )

/*++

Routine Description:

    Validates and decodes the trailer at the end of a datagram.

Arguments:

    Datagram          - Supplies the received datagram.

    DatagramSizeBytes - Supplies the size of the received datagram in bytes.

    Trailer           - Receives the decoded datagram trailer.

Return Value:

    int

    1 for a valid trailer or 0 otherwise.

--*/

{
    if (DatagramSizeBytes < LMQW_UDP_TRAILER_SIZE)
    {
        return 0;
    }

    const uint8_t* Source = Datagram + (DatagramSizeBytes - LMQW_UDP_TRAILER_SIZE);

    Trailer->Version = Source[4];
    Trailer->Kind = Source[5];

    Trailer->SessionId = (uint32_t)LmqwGetLe(Source + 8,
                                             4);

    Trailer->Sequence = (uint32_t)LmqwGetLe(Source + 12,
                                            4);

    return (memcmp(Source,
                   LMQW_UDP_MAGIC,
                   4) == 0) &&
           (Trailer->Version == LMQW_UDP_VERSION) &&
           (Trailer->SessionId != 0);
}

static inline
size_t
LmqwEncodeSegmentHeader (
    uint8_t* Destination,
    size_t DestinationSizeBytes,
    uint8_t Type,
    uint64_t Value,
    uint64_t Timestamp
    )

/*++

Routine Description:

    Writes the segment header and its variable-length fields.

    Writes a segment header, its size or count field and its timestamp. A
    value of zero has no field. Any other value is stored minus one, in the
    smallest field that holds it. Returns the number of bytes written, or
    zero if they do not fit.

Arguments:

    Destination          - Receives the destination buffer.

    DestinationSizeBytes - Supplies the capacity of the destination buffer
                           in bytes.

    Type                 - Supplies the segment type to encode.

    Value                - Supplies the segment size or count to encode.

    Timestamp            - Supplies the timestamp carried by the frame or
                           segment.

Return Value:

    size_t

    The number of bytes written, or zero if the header does not fit.

--*/

{
    const size_t FieldSize = (Value != 0) ? LmqwSizeofVariable(Value - 1) : 0;
    const size_t HeaderSize = 1 + FieldSize + ((Timestamp != 0) ? 8 : 0);

    if ((HeaderSize > DestinationSizeBytes) || (FieldSize > 7))
    {
        return 0;
    }

    //
    // The byte count of the field is in bits 3..4 of a message header, and in
    // bits 5..7 of the header of a frame.
    //

    const unsigned Shift = (Type == LMQW_SEGMENT_MESSAGE_HEADER) ? 3 : 5;

    Destination[0] = (uint8_t)(Type | ((Timestamp != 0) ? LMQW_SEGMENT_HAS_TIMESTAMP : 0) | (FieldSize << Shift));

    if (FieldSize != 0)
    {
        LmqwPutLe(Destination + 1,
                  Value - 1,
                  FieldSize);
    }

    if (Timestamp != 0)
    {
        LmqwPutLe(Destination + 1 + FieldSize,
                  Timestamp,
                  8);
    }

    return HeaderSize;
}

static inline
size_t
LmqwEncodeMessage (
    uint8_t* Destination,
    size_t DestinationSizeBytes,
    const LMQW_FRAME* Frames,
    size_t FrameCount
    )

/*++

Routine Description:

    Encodes a complete message in one transport buffer.

    Encodes a message. A message of one frame is a single-frame segment. Any
    other message is a message header followed by its data frames. Returns
    the number of bytes written, or zero if the whole message does not fit:
    a message never spans transport buffers.

Arguments:

    Destination          - Receives the destination buffer.

    DestinationSizeBytes - Supplies the capacity of the destination buffer
                           in bytes.

    Frames               - Supplies the array of frame descriptors.

    FrameCount           - Supplies the number of message frames.

Return Value:

    size_t

    The number of bytes written, or zero if the message cannot be encoded.

--*/

{
    size_t Offset = 0;

    if (FrameCount > LMQW_MAX_FRAME_COUNT)
    {
        return 0;
    }

    if (FrameCount != 1)
    {
        Offset = LmqwEncodeSegmentHeader(Destination,
                                         DestinationSizeBytes,
                                         LMQW_SEGMENT_MESSAGE_HEADER,
                                         FrameCount,
                                         0);

        if (Offset == 0)
        {
            return 0;
        }
    }

    for (size_t Index = 0; Index < FrameCount; Index++)
    {
        const size_t HeaderSize = LmqwEncodeSegmentHeader(Destination + Offset,
                                                          DestinationSizeBytes - Offset,
                                                          (FrameCount == 1) ? LMQW_SEGMENT_SINGLE_FRAME : LMQW_SEGMENT_DATA_FRAME,
                                                          Frames[Index].Size,
                                                          Frames[Index].Timestamp);

        if ((HeaderSize == 0) || (Frames[Index].Size > (DestinationSizeBytes - Offset - HeaderSize)))
        {
            return 0;
        }

        Offset += HeaderSize;

        if (Frames[Index].Size != 0)
        {
            memcpy(Destination + Offset,
                   Frames[Index].Data,
                   (size_t)Frames[Index].Size);

            Offset += (size_t)Frames[Index].Size;
        }
    }

    return Offset;
}

static inline
size_t
LmqwDecodeSegmentHeader (
    const uint8_t* Source,
    size_t SourceSizeBytes,
    size_t FieldSize,
    uint64_t* Value,
    uint64_t* Timestamp
    )

/*++

Routine Description:

    Reads the size or count field and timestamp of a segment header.

    Reads the size or count field and the timestamp that follow a segment
    header. Returns the size of the header and its fields, or zero if they
    are not all in the buffer.

Arguments:

    Source          - Supplies the source bytes.

    SourceSizeBytes - Supplies the number of source bytes available.

    FieldSize       - Supplies the width of the encoded value field in
                      bytes.

    Value           - Receives the decoded segment size or count.

    Timestamp       - Receives the timestamp carried by the frame or
                      segment.

Return Value:

    size_t

    The header size including its fields, or zero for incomplete input.

--*/

{
    const int HasTimestamp = (Source[0] & LMQW_SEGMENT_HAS_TIMESTAMP) != 0;
    const size_t HeaderSize = 1 + FieldSize + (HasTimestamp ? 8 : 0);

    *Value = 0;
    *Timestamp = 0;

    if (HeaderSize > SourceSizeBytes)
    {
        return 0;
    }

    if (FieldSize != 0)
    {
        *Value = LmqwGetLe(Source + 1,
                           FieldSize) + 1;
    }

    if (HasTimestamp)
    {
        *Timestamp = LmqwGetLe(Source + 1 + FieldSize,
                               8);
    }

    return HeaderSize;
}

static inline
size_t
LmqwDecodeFrame (
    const uint8_t* Source,
    size_t SourceSizeBytes,
    uint8_t Type,
    LMQW_FRAME* Frame
    )

/*++

Routine Description:

    Decodes one frame and returns a view into the source buffer.

    Decodes a frame: a single-frame message or a data frame, as Type tells.
    Returns the number of bytes consumed, or zero if the frame is malformed.

Arguments:

    Source          - Supplies the source bytes.

    SourceSizeBytes - Supplies the number of source bytes available.

    Type            - Supplies the segment type of the frame to decode.

    Frame           - Receives the decoded frame.

Return Value:

    size_t

    The number of bytes consumed, or zero for a malformed frame.

--*/

{
    //
    // Bits 3..4 are reserved in the header of a frame.
    //

    if ((SourceSizeBytes == 0) || ((Source[0] & 0x03) != Type) || ((Source[0] & 0x18) != 0))
    {
        return 0;
    }

    const size_t HeaderSize = LmqwDecodeSegmentHeader(Source,
                                                      SourceSizeBytes,
                                                      Source[0] >> 5,
                                                      &Frame->Size,
                                                      &Frame->Timestamp);

    if ((HeaderSize == 0) || (Frame->Size > (SourceSizeBytes - HeaderSize)))
    {
        return 0;
    }

    Frame->Data = Source + HeaderSize;

    return HeaderSize + (size_t)Frame->Size;
}

static inline
int
LmqwDecodeMessage (
    const uint8_t* Source,
    size_t SourceSizeBytes,
    LMQW_FRAME* Frames,
    size_t FrameCapacity,
    size_t* FrameCount,
    size_t* ConsumedBytes
    )

/*++

Routine Description:

    Decodes a message or skips a control segment at the start of a transport
    buffer.

    Call this repeatedly until the transport buffer is consumed. Decoded
    frames point into the source buffer.

Arguments:

    Source          - Supplies the source bytes.

    SourceSizeBytes - Supplies the number of source bytes available.

    Frames          - Receives the array of frame descriptors.

    FrameCapacity   - Supplies the number of entries available in the frame
                      array.

    FrameCount      - Receives the number of message frames.

    ConsumedBytes   - Receives the number of source bytes consumed.

Return Value:

    int

    An LMQW_DECODE_ result indicating a decoded message, skipped segment,
    malformed input, or insufficient frame capacity.

--*/

{
    *FrameCount = 0;
    *ConsumedBytes = 0;

    if (SourceSizeBytes == 0)
    {
        return LMQW_DECODE_MALFORMED;
    }

    const uint8_t Type = Source[0] & 0x03;

    if (Type == LMQW_SEGMENT_SINGLE_FRAME)
    {
        if (FrameCapacity < 1)
        {
            return LMQW_DECODE_TOO_MANY_FRAMES;
        }

        *ConsumedBytes = LmqwDecodeFrame(Source,
                                         SourceSizeBytes,
                                         LMQW_SEGMENT_SINGLE_FRAME,
                                         &Frames[0]);

        if (*ConsumedBytes == 0)
        {
            return LMQW_DECODE_MALFORMED;
        }

        *FrameCount = 1;

        return LMQW_DECODE_MESSAGE;
    }

    if (Type == LMQW_SEGMENT_CONTROL)
    {
        //
        // No control code carries data: the segment is its header and its
        // optional timestamp.
        //

        uint64_t Value;
        uint64_t Timestamp;

        *ConsumedBytes = LmqwDecodeSegmentHeader(Source,
                                                 SourceSizeBytes,
                                                 0,
                                                 &Value,
                                                 &Timestamp);

        return (*ConsumedBytes != 0) ? LMQW_DECODE_SKIPPED : LMQW_DECODE_MALFORMED;
    }

    //
    // A data frame is valid only after a message header. Bits 5..7 are
    // reserved in a message header.
    //

    if ((Type != LMQW_SEGMENT_MESSAGE_HEADER) || ((Source[0] & 0xe0) != 0))
    {
        return LMQW_DECODE_MALFORMED;
    }

    uint64_t Count;
    uint64_t Timestamp;

    size_t Offset = LmqwDecodeSegmentHeader(Source,
                                            SourceSizeBytes,
                                            (Source[0] >> 3) & 0x03,
                                            &Count,
                                            &Timestamp);

    //
    // Each frame takes at least one byte.
    //

    if ((Offset == 0) || (Count > LMQW_MAX_FRAME_COUNT) || (Count > (SourceSizeBytes - Offset)))
    {
        return LMQW_DECODE_MALFORMED;
    }

    if (Count > FrameCapacity)
    {
        return LMQW_DECODE_TOO_MANY_FRAMES;
    }

    for (size_t Index = 0; Index < (size_t)Count; Index++)
    {
        const size_t FrameSize = LmqwDecodeFrame(Source + Offset,
                                                 SourceSizeBytes - Offset,
                                                 LMQW_SEGMENT_DATA_FRAME,
                                                 &Frames[Index]);

        if (FrameSize == 0)
        {
            return LMQW_DECODE_MALFORMED;
        }

        Offset += FrameSize;
    }

    *FrameCount = (size_t)Count;
    *ConsumedBytes = Offset;

    return LMQW_DECODE_MESSAGE;
}

#endif // LWMQ_WIRE_H
