###################
Tracing and Logging
###################

Failures can produce diagnostic messages with an error code and context. To
see this output, run the application under a debugger and reproduce the
failure.

LwMQ also produces Windows TraceLogging events. Collect them with
`Windows Performance Recorder (WPR) and Windows Performance Analyzer (WPA)`_,
or view them with tools such as `TraceView`_. Event availability depends on
the runtime version and build.

Kernel or scheduler recording can require an elevated recorder. Keep the
workload in its normal launch context, and use the same context for baseline
and recorded measurements. Reading an accessible trace in WPA normally
needs no elevation. See :doc:`permissions`.

.. _TraceView: https://learn.microsoft.com/en-us/windows-hardware/drivers/devtest/traceview
.. _Windows Performance Recorder (WPR) and Windows Performance Analyzer (WPA): https://learn.microsoft.com/en-us/windows-hardware/test/wpt/windows-performance-analyzer

The ETW provider GUID for the messaging component is:

.. code:: text

   {7da8eabe-76ce-556e-7a7e-63e75c6c78f5}

.. seealso::

   * :doc:`telemetry` for the scope of runtime diagnostic output.
   * :doc:`debugging` for using traces together with other diagnostic evidence.
