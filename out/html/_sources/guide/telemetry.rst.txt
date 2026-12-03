#########
Telemetry
#########

LwMQ runtime components do not send telemetry to a remote service.
They can produce local diagnostic output and ETW events. See
:doc:`tracelogging` for collection tools. Applications decide whether to
collect or forward their own diagnostics and metrics.
