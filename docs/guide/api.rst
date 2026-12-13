###
API
###

LwMQ exposes C functions and opaque handles. The published headers support
C and C++. Other languages can use bindings for the C binary interface.
See :doc:`../api/index` for declaration and return-value conventions.

Use the headers and runtime supplied for the release you deploy. Check
initialization results and review release notes when updating an application.
Do not infer compatibility with a different release from matching function
names alone.

Public function names start with ``Lmq``. Most type names start with
``LMQ_``, and pointer aliases use ``PLMQ_`` or ``PCLMQ_``.

Function names describe an action and an object. For example,
``LmqCreateChannel()`` creates a channel, and ``LmqPostMessage()`` posts a
message to a queue. The API reference identifies the matching cleanup
operation for each resource and the ownership changes associated with it.

Most functions return an ``HRESULT`` status. Check the documented result
codes as well as success or failure. A success code can carry information
that the caller must handle explicitly.

Independent clients can implement the public :doc:`message encoding
<../transports/wire-format>` and :doc:`transport wire protocols
<../transports/transport-protocols>` without using the Windows DLLs.

.. seealso::

   * :doc:`messaging-lifecycle`
     for the ownership and close rules that apply when calling the messaging
     API.
   * :doc:`sdk` for headers, import libraries, and toolchain setup.
