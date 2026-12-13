#############
Debug Symbols
#############

The SDK includes PDB files that match its runtime binaries. Use
``%LMQ_SDK_SYMBOLS%`` as a local symbol path. Symbols must match the binary
version being debugged.

The public symbol server contains symbols for published runtime and tool
versions:

.. code:: text

   https://www.lwmq.net/symbols

Add this URL in Visual Studio under
**Tools > Options > Debugging > Symbols**, or configure it as a symbol server
in WinDbg. The URL serves debugger requests.

A symbol server lets a debugger load matching symbols for older binaries
and crash dumps, including on machines without the SDK. See
:doc:`tracelogging` for diagnostic output and :doc:`bugcheck` for fail-fast
behavior.

.. seealso::

   * :doc:`troubleshooting` for identifying the first failing layer.

   * :doc:`telemetry` for the scope of local diagnostic output.
   * :doc:`tutorial-buffers-and-frames`
     for sizing buffers and reading channel counters while diagnosing an
     exchange.
