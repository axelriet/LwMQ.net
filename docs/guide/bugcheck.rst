#####################
BugChecks (Fail Fast)
#####################

LwMQ distinguishes recoverable errors from invalid state. A recoverable
validation or I/O failure returns an ``HRESULT``. A critical programming
error can terminate the calling process through a fail-fast operation.

For example, an invalid object handle can trigger fail-fast termination.
Capture a crash dump and call stack to investigate the misuse or defect.
Check returned status codes and follow ownership rules on both success and
failure. Do not attempt to recover from a fail-fast error by continuing to
use the affected handles.

See :doc:`debugging` and :doc:`tracelogging` for symbols and diagnostics.

.. seealso::

   * :doc:`tools`
     for command-line tools that help diagnose the failing deployment.
