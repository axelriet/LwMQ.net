##################
LwMQ API Reference
##################

The LwMQ API reference gives detailed information about the function
families and types of the LwMQ API: their parameters, return values,
and usage notes.

.. toctree::
   :maxdepth: 2

   common-types
   messaging
   locator
   locator-wire
   caching
   segmented-cache
   hashing
   storage
   compression
   utilities/index

API Conventions
===============

.. c:macro:: LMQAPI

   Declares an exported C-linkage function that returns ``HRESULT`` and uses
   the Windows calling convention. The published headers support C and
   C++17 or later. Other languages can use the binary interface through
   bindings. ``LMQ_NOEXCEPT`` supplies the C++ exception specification and
   expands to nothing in C.

Check return values with ``SUCCEEDED()`` and ``FAILED()``. Some functions
return ``S_FALSE`` to indicate a distinct successful result, so read each
function's usage notes. A timeout is normally
``HRESULT_FROM_WIN32(WAIT_TIMEOUT)``.

Function prototypes below omit SAL annotations. The installed headers give
the declarations, annotations, types, and flags for the installed SDK.

.. c:macro:: LMQAPI_BOOL

   Declares an exported C-linkage function that returns ``BOOL`` and uses
   the Windows calling convention. Read the function's contract for the
   meaning of its result.

.. c:macro:: LMQAPI_VOID

   Declares an exported C-linkage function that returns ``VOID`` and uses
   the Windows calling convention.

.. seealso::

   * :doc:`../guide/getting-started`
     for the SDK and linker setup that the examples use.
