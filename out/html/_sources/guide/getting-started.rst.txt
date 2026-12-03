###############
Getting Started
###############

Install the :doc:`sdk` on the development machine. It contains the headers,
import libraries, symbols, test tools, and runtime installer. Restart command
prompts and Visual Studio after installation so that they receive the SDK
environment variables.

1. Add ``%LMQ_SDK_INCLUDE%`` to the compiler's include directories.
2. Add ``%LMQ_SDK_LIB%`` to the linker's library directories.
3. Include the header for the required component and link its import library.
4. Install the runtime on each target machine. See :doc:`installation`.

For messaging, include ``api-lwmq-messaging.h`` and link
``api-lwmq-messaging-1-0.lib``. Call
``LmqInitialize(LMQ_CURRENT_API_VERSION)`` before other messaging calls.
For a message endpoint, create a channel, add its transports and send
queues, then open it with the required role and receive queue. Check every
returned ``HRESULT``. See :doc:`channel-types` for raw endpoints and
forwarding channels.

Use matching transport descriptors on the two sides, with local and remote
addresses appropriate to their roles. ``tcp://127.0.0.1:5555`` is suitable
for a first test between two processes on one machine. IPC is also suitable
when both processes use the same Windows account at medium integrity or higher.
See :doc:`tools` for commands that check connectivity before you write code.

When finished, close and destroy channels, release messages, and call
``LmqTerminate()``. Observe message ownership and thread lifetime rules in
:doc:`../api/messaging`. The :doc:`samples` show complete applications.
