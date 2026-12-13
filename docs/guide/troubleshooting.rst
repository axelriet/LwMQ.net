Troubleshooting LwMQ
====================

Start at the layer that reported the failure. Record the first
``HRESULT`` in hexadecimal, the function that returned it, and the
operation that was in progress. If a channel reports a permanent
failure, read its failure status before closing it.

.. contents:: On this page
   :local:
   :depth: 1

.. _triage-messaging:

Find the First Failing Layer
----------------------------

.. list-table::
   :header-rows: 1
   :widths: 25 37 38

   * - Symptom
     - First check
     - What to do with the result
   * - The process cannot load the runtime.
     - Check process architecture, installed package, and the path of the
       DLL the application loads.
     - Install the matching signed runtime on that machine. Verify
       loading with :doc:`getting-started`. See :doc:`compatibility`.
   * - A channel fails to open.
     - Record the descriptor, role, direction flags, buffer size, and
       buffer counts. Look up the first failing return value.
     - Check the transport's prerequisites. Verify port availability,
       endpoint access, and channel cardinality. See
       :ref:`transport-channel-compatibility` and :doc:`permissions`.
   * - A post succeeds and the receiver gets nothing.
     - Check channel failure status and send and receive counters on both
       ends. Check the queue policy and receive size limits.
     - If the sender has queued work, check connection and backpressure.
       If receive-drop counters increase, compare limits with the encoded
       message and frame count. If receives increase, check the
       application's queue reader, topic filter, and payload handling.
   * - A peer reconnects and some work is missing.
     - Compare request identifiers and application replies across the
       disconnect. Check whether the sender can recover its pending work.
     - Use the application recovery policy for requests with unknown
       outcomes. Detect duplicates if you retry. Reproduce the disconnect
       with :ref:`peer-recovery-exercise`.
   * - The locator returns an endpoint and the data path fails.
     - Check the returned namespace, service instance, state, and endpoint.
       Record the channel's actual connect result.
     - Check the data path independently of discovery. For a directed
       route, compare each link GUID and generation with the configured
       switch egress. Resolve and verify the reply route separately.
       See :ref:`directed-switch-two-hosts`.
   * - A switch service stops or a receiver times out.
     - Query the service state. Read the first switch error. Confirm the
       direction and role of each port and the buffer size on both peers.
     - Check that the service account can open its endpoints. Reproduce
       with the finite sender and receiver in :ref:`deploy-windows-relay`.
   * - A TLS-based connection fails.
     - Check the server certificate and private-key access. On the client,
       check the expected identity and certificate trust.
     - Correct the credential, name, or chain. Repeat the test with peer
       validation enabled. See :ref:`transport-certificates`.
   * - An MQTT sender drains and the subscriber prints nothing.
     - Check adapter startup and the gateway's broker outcome. Confirm
       the exact subscription topic and broker endpoint.
     - Resolve signing or broker errors first. Repeat with a fresh topic
       or broker and check output in the subscriber window.
       See :ref:`mqtt-broker-exercise`.

Read the Evidence
-----------------

Use ``LMQ_CHANNELCONTROLCODE_GETFAILURESTATUS`` to read the recorded
channel failure. Use ``LMQ_CHANNELCONTROLCODE_GETSTATISTICS`` for channel
counters and ``LMQ_TRANSPORTCONTROL_GETSTATISTICS`` for transport
counters. Interpret the transport counters with that transport's guide.
Read them before and after one test exchange so you can identify what
changed. A counter can report a send, a receipt, or a discard. An
application reply can confirm processing.

.. code-block:: powershell

   Get-Service -Name $ServiceName
   Get-NetTCPConnection -State Listen -LocalPort $IngressPort

Set ``$ServiceName`` and ``$IngressPort`` to the configured values. A
TCP listener confirms a local bind. Use the application protocol to
verify that the peer accepts and processes traffic. Named pipes, IPC,
and Hyper-V sockets use their own endpoint checks.

Collect traces if the first failure and counters do not identify the
problem. See :doc:`tracelogging` for local ETW capture and :doc:`debugging`
for matching symbols. Use captures from an isolated reproduction or
apply your deployment's rules for handling credentials, payloads, and
endpoint identifiers.

Record a Reproduction
---------------------

Write down the SDK and runtime versions, projection version, Windows
version, and relevant optional drivers. Record which process runs under
which account. Include both endpoint descriptors, directions, buffer
limits, and the first failure or counter change. Include the expected
application result and the smallest command or sample that reproduces
the observed result.
