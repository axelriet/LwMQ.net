###################
Supporting Features
###################

LwMQ provides :doc:`../api/hashing`, :doc:`../api/compression`, and
:doc:`../api/utilities/index` APIs that can be used with messaging or on
their own.

- Use a checksum to detect accidental data corruption.
- Select cryptographic authentication for sender verification and deliberate
  changes. LwMQ's HMAC-named functions use the LwMQ-specific format. See
  :doc:`../api/hashing` before using them. The application must manage the
  key and verify the authentication value.
- Compress data when the reduction in storage or transfer size justifies
  the CPU cost. Measure with representative payloads; encrypted or already
  compressed data often gains little from compression.
- Use the key generation and hashing functions to produce 128-bit cache and
  storage keys. Account for possible hash collisions.

These features are explicit API operations. Adding a checksum, HMAC, or
compressed frame to a message is an application protocol decision; selecting
a transport does not apply them automatically.

.. seealso::

   * :doc:`tutorial-keys-and-authentication`
     for verifying an authentication value with the expected key.
   * :doc:`tutorial-compressed-storage`
     for compressing, restoring, and storing data.
   * :doc:`tutorial-files`
     for practical file cleanup, hashing, and duration measurement.
