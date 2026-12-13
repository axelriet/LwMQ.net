################################
Common Types and Pointer Aliases
################################

The installed SDK headers define the exact C and C++ declarations, layout,
alignment, and annotations. This index links common type names to their API
families. See :doc:`index` for calling conventions and result handling.

A ``P`` alias is a pointer type. A ``PC`` alias points to const data.
The function's parameter contract determines whether a pointer is optional,
which bytes are valid, and who owns the object. A pointer alias alone grants
no ownership. Handle output and release functions commonly take a pointer to
a handle variable so they can update that variable.

Keys, Hashes, and Authentication
================================

``api-lwmq-common.h`` declares the key type. ``api-lwmq-hash.h`` declares
hashes, additional entropy, HMAC values, and HMAC contexts. See :doc:`hashing`
for the functions, alignment requirements, and key-protection rules.

.. c:type:: LMQ_KEY

   A 128-bit application key value.

.. c:type:: PLMQ_KEY

   Pointer to a mutable :c:type:`LMQ_KEY` value.

.. c:type:: PCLMQ_KEY

   Pointer to a const :c:type:`LMQ_KEY` value.

.. c:type:: LMQ_HASH

   A 128-bit hash value.

.. c:type:: PLMQ_HASH

   Pointer to a mutable :c:type:`LMQ_HASH` value.

.. c:type:: PCLMQ_HASH

   Pointer to a const :c:type:`LMQ_HASH` value.

.. c:type:: LMQ_ENTROPY

   A 128-bit additional-entropy value used by the APIs that accept it.

.. c:type:: PLMQ_ENTROPY

   Pointer to a mutable :c:type:`LMQ_ENTROPY` value.

.. c:type:: PCLMQ_ENTROPY

   Pointer to a const :c:type:`LMQ_ENTROPY` value.

.. c:type:: LMQ_HMAC

   A 128-bit HMAC value.

.. c:type:: PLMQ_HMAC

   Pointer to a mutable :c:type:`LMQ_HMAC` value.

.. c:type:: PCLMQ_HMAC

   Pointer to a const :c:type:`LMQ_HMAC` value.

.. c:type:: LMQ_HMAC_CONTEXT

   Opaque caller-owned state for incremental HMAC operations. Initialize and use it through the HMAC functions.

.. c:type:: PLMQ_HMAC_CONTEXT

   Pointer to a mutable :c:type:`LMQ_HMAC_CONTEXT` value.

.. c:type:: PCLMQ_HMAC_CONTEXT

   Pointer to a const :c:type:`LMQ_HMAC_CONTEXT` value.

Cache Parameters and Results
============================

These aliases are declared in ``api-lwmq-cache.h`` and
``api-lwmq-segmented-cache.h``. See :doc:`caching` and :doc:`segmented-cache`
for handle lifetimes, callbacks, and metrics.

.. c:type:: PLMQ_CACHE

   Pointer to an ``LMQ_CACHE`` handle variable.

.. c:type:: PCLMQ_CACHEPARAMETERS

   Pointer to const ``LMQ_CACHEPARAMETERS`` configuration.

.. c:type:: PLMQ_CACHEMETRICS

   Pointer to mutable ``LMQ_CACHEMETRICS`` output.

.. c:type:: PLMQ_SEGMENTEDCACHE

   Pointer to an ``LMQ_SEGMENTEDCACHE`` handle variable.

.. c:type:: PLMQ_SEGMENTEDCACHEMETRICS

   Pointer to mutable ``LMQ_SEGMENTEDCACHEMETRICS`` output.

Storage and Compression
=======================

``api-lwmq-storage.h`` declares these aliases. See :doc:`storage` for store
handles and :doc:`compression` for workspace and compressed-data lifetimes.

.. c:type:: PLMQ_KVSTORE

   Pointer to an ``LMQ_KVSTORE`` handle variable.

.. c:type:: LMQ_COMPRESSIONTYPE

   Compression-method value. The installed header defines the DWORD-sized
   representation and the ``LMQ_COMPRESSION_NONE``, ``LMQ_COMPRESSION_LZ4``,
   and ``LMQ_COMPRESSION_DEFLATE`` values. Each function documents its accepted methods.

.. c:type:: PLMQ_COMPRESSIONWORKSPACE

   Pointer to an ``LMQ_COMPRESSIONWORKSPACE`` handle variable.

.. c:type:: PLMQ_COMPRESSEDDATA

   Pointer to an ``LMQ_COMPRESSEDDATA`` handle variable.

.. seealso::

   * :doc:`../guide/tutorial-keys-and-authentication`
     for generating keys and encoding them for exchange.
