#########
Telemetry
#########

LwMQ runtime components do not send telemetry to a remote service.
They can produce local diagnostic output and ETW events. See
:doc:`tracelogging` for collection tools. Applications decide whether to
collect or forward their own diagnostics and metrics.

.. figure:: /diagrams/guide-telemetry-local-diagnostics.svg
   :alt: Local telemetry and collection. The runtime writes eligible diagnostics and ETW events locally. An application can choose to collect or forward its diagnostics.
   :width: 273px
   :figclass: lwmq-diagram

.. seealso::

   * :doc:`tutorial-buffers-and-frames`
     for collecting counters and failure status from a channel.
   * :doc:`debugging` for correlating traces with a process failure.
