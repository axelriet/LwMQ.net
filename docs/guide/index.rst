###############
LwMQ User Guide
###############

Introduction
============

LwMQ is a Windows library for messaging, in-memory caching, and persistent
key-value storage. It also provides hashing, HMACs, key generation, data
compression, and file utilities.

Applications communicate through direct channels and configured buffer
forwarders. LmqLocator provides service discovery and directed route
resolution. Select a transport for the required scope: threads in one process,
processes on one machine, virtual machines, or hosts on a network. See
:doc:`../transports/index` for the supported transports and their requirements.

The C-style API uses opaque handles and returns status codes. Components are
available as separate DLLs, so an application can use the features it needs.
New to messaging? Read :doc:`concepts` first. See :doc:`getting-started` for
setup and :doc:`requirements` for runtime requirements.

- Samples: `LwMQ Samples (GitHub)`_
- SDK: https://www.lwmq.net

.. _LwMQ Samples (GitHub): https://github.com/axelriet/LwMQ.net/tree/main/samples

User Guide Sections
===================

   .. toctree::
      :maxdepth: 1

      concepts
      getting-started
      why-lwmq
      scenarios
      scenario-patterns
      distributed-systems
      messaging
      messaging-lifecycle
      reliability
      performance
      queues
      barriers
      barrier-tutorials
      barrier-autoincrement
      barrier-patterns
      barrier-labs
      pub-sub
      channel-types
      protobuf
      switch
      switch-graphs
      lmqswitch
      locator
      locator-switch-scenarios
      caching
      storage
      supporting-features
      philosophy
      api
      bugcheck
      tracelogging
      debugging
      troubleshooting
      exceptions
      telemetry
      installation
      compatibility
      licensing
      platform
      requirements
      permissions

Tutorials
=========

If you are new to messaging, run the first exchange in :doc:`getting-started`.
Use the frame tutorial to see what the channel delivers. Then try the
:ref:`TCP recovery exercise <peer-recovery-exercise>` to see what changes
when the receiver disconnects.

For data handling, start with a cache miss, a compression round trip, or
verification of an authentication tag. Each tutorial links a complete
sample you can run before adapting the code.

   .. toctree::
      :maxdepth: 1

      tutorial-buffers-and-frames
      deployment-labs
      lmqgateway
      tutorial-cache-callbacks
      tutorial-secure-cache
      tutorial-compressed-storage
      tutorial-keys-and-authentication
      tutorial-files

See also :ref:`msmq-queue-tutorial` for a queued transport exercise.

Software Development Kit
========================

   .. toctree::
      :maxdepth: 1

      sdk
      coding-assistants
      linux-interop
      cpp
      rust
      python
      csharp
      samples
      verify-examples
      tools


