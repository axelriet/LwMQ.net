****************
LwMQ Wire Format
****************

This page specifies the message encoding used inside transport buffers.
Independent clients can use it to exchange messages with LwMQ endpoints.
See :doc:`transport-protocols` for connection setup, transport envelopes,
and the distinction between message and raw-buffer peers.

The definitions describe the current runtime and the published
``api-lwmq-messaging-wireformat.h`` header. Use explicit byte operations
when implementing another client to preserve the byte offsets and bit positions
across compilers and languages.

See :doc:`wireshark` to inspect this encoding in a packet capture.

Buffer Boundaries and Byte Order
================================

A transport buffer contains one or more complete messages, concatenated
without padding. A message does not span transport buffers. The complete
encoded message, including its metadata, must fit in a buffer accepted by
the receiving endpoint. The transport envelope supplies the buffer length.

All multibyte integers in this **message encoding** are unsigned and
little-endian. Transport envelopes have their own rules; for example, the
LLDP envelope uses big-endian fields.

Raw channels exchange application-defined bytes. Configure both endpoints
to use the same payload format. The message encoding below applies to
message channels over buffered transports. The ``inproc://`` transport
moves process-local message objects. :doc:`ipc-direct` exchanges
single-frame messages through shared memory with matching LwMQ runtimes.

Segment Header
==============

Every segment starts with one byte. Bit 0 is the least significant bit.
Bits 0 and 1 select the segment type; bit 2 indicates an optional timestamp.

.. list-table::
   :header-rows: 1
   :widths: 8 25 67

   * - Type
     - Meaning
     - Remaining header bits
   * - 0
     - Single-frame message
     - Bits 3..4: zero. Bits 5..7: payload-size field byte count.
   * - 1
     - Message header
     - Bits 3..4: frame-count field byte count. Bit 5: a topic follows.
       Bits 6..7: zero.
   * - 2
     - Data frame
     - Bits 3..4: zero. Bits 5..7: payload-size field byte count.
   * - 3
     - Control segment
     - Bits 3..7: control code.

Variable Sizes and Counts
=========================

A nonzero payload size or frame count is represented by its value minus one,
stored least significant byte first. The header records the number of bytes
in that field. Encode the value in the smallest number of bytes that holds
it; even a value-minus-one of zero needs one byte.

A field byte count of zero means a value of zero and has no following size
or count bytes. It does **not** mean a value of one.

Payload-size fields use 0..7 bytes. Frame-count fields written by the current
encoder use 0..2 bytes, for at most 65,535 frames. The decoder also accepts
a three-byte frame count if its decoded value is at most 65,535. Buffer
capacity and receive-message limits apply in addition to these format limits.

For example:

* A zero-byte frame has no size field.
* A one-byte frame has one size byte, ``00``.
* A 256-byte frame has one size byte, ``FF``.
* A 257-byte frame has two size bytes, ``00 01``.

Messages and Frames
===================

A single-frame message uses type 0:

.. code:: text

   [type-0 header] [payload size - 1, if present]
   [timestamp, if present] [payload]

A message with zero or multiple frames uses a type-1 header, then exactly
the declared number of type-2 frames:

.. code:: text

   [type-1 header] [frame count - 1, if present] [timestamp, if present]
   [topic, 16 bytes, if bit 5 is set]
   [type-2 header] [payload size - 1, if present] [timestamp, if present] [payload]
   ... remaining declared frames ...

A message with a topic always uses a type-1 header, also when it has one
frame or none. The topic is not a frame and is not counted in the frame
count. It is 16 bytes, copied as they are: the first eight bytes are the
class of the topic and the last eight its item, each a little-endian 64-bit
integer. The all-zero topic is not valid.

Type-2 segments are valid only as frames of a preceding message header.
They cannot appear as top-level messages. A type-1 message with zero frames
ends after its header and optional timestamp. No terminator or alignment
padding follows a message.

A timestamp occupies eight bytes immediately after the variable-size field.
It is Windows NT time: 100-nanosecond intervals since January 1, 1601, UTC.
The current encoder omits zero timestamps and does not set a timestamp on
type-1 message headers. Timestamps are application metadata; they do not
synchronize clocks or schedule message delivery.

Control Segments
================

The current format defines no control-code payloads. The decoder consumes a
type-3 header and its optional eight-byte timestamp, then ignores that segment.
Do not append command-specific data to it: those bytes would be interpreted
as subsequent segments. Put application commands in ordinary message frames.

Validation
==========

Validate the whole buffer before exposing any of its messages. A truncated
header, size field, timestamp, or payload makes the buffer malformed. So do
nonzero reserved bits, an invalid frame sequence, or a frame count or payload
that cannot fit the supplied buffer. The runtime discards the whole malformed
buffer, including otherwise valid messages earlier in it.

Apply application limits before you allocate memory from sizes that a peer
supplies. The receive-message-size option of the channel can discard a
correctly structured message whose total frame payload is larger than that
limit. The other correct messages in its buffer stay available for
delivery. See :doc:`../api/messaging` for that option and the discard
counters.

Byte Examples
=============

The following hexadecimal bytes contain no transport envelope:

.. list-table::
   :header-rows: 1
   :widths: 45 55

   * - Message
     - Encoded bytes
   * - Zero frames
     - ``01``
   * - One empty frame
     - ``00``
   * - One frame containing ASCII ``A``
     - ``20 00 41``
   * - Two frames: ASCII ``A``, then an empty frame
     - ``09 01 22 00 41 02``

For the last example, ``09`` selects a message header with one frame-count
byte. ``01`` represents two frames. ``22 00 41`` is a type-2 frame with a
one-byte payload, and ``02`` is an empty type-2 frame.

A buffer can concatenate these encodings. For example, ``20 00 41 00``
contains two messages: one with an ``A`` frame, then one with an empty frame.
For a TCP connection, add the connection preamble and the per-buffer frame
header specified in :doc:`transport-protocols`.

.. seealso::

   * :doc:`../guide/tutorial-buffers-and-frames`
     for composing and enumerating messages with the SDK.
