.. _lwmq-wireshark:

****************************
LwMQ Dissector for Wireshark
****************************

The LwMQ dissector for Wireshark shows transport framing and encoded
messages in packet captures. Expand the LwMQ entry in the packet details
to inspect message frame counts, payloads, and timestamps when present.
See :doc:`transport-protocols` for the transport envelopes and
:doc:`wire-format` for LwMQ message encoding.

Install the Dissector on Windows
================================

1. Use a dissector DLL built for your Wireshark version and architecture.
2. In Wireshark, open **Help**, select **About Wireshark**, and open the
   **Folders** tab to locate the personal plug-in folder. Put the DLL in
   the versioned ``epan`` directory, for example
   ``%APPDATA%\Wireshark\plugins\4.6\epan`` for Wireshark 4.6.
3. Restart Wireshark and check the **Plugins** tab in **About Wireshark**
   for the LwMQ dissector. From a terminal, ``tshark -G plugins`` lists
   the plug-ins that TShark loaded.

See `Wireshark plug-in folders <https://www.wireshark.org/docs/wsug_html_chunked/ChPluginFolders.html>`_
for the directory layout.

Inspect a Capture
=================

Open an existing capture or capture the interface that carries the LwMQ
connection. For TCP, start capturing before the peers connect so the
capture includes the LwMQ preamble. Apply the ``lwmq`` display filter. On
a known LwMQ TCP or UDP port, use **Analyze**, **Decode As** to select the
corresponding LwMQ dissector when needed.

For encrypted traffic, configure Wireshark to decrypt the transport before
inspecting LwMQ fields. For raw channels with an application-defined
payload, use the transport fields to inspect the buffer and the
application's format to interpret its contents.

To print the packet number and decoded message frame count from a capture
with TShark, run:

.. code-block:: text

   tshark -r capture.pcapng -Y lwmq -T fields -e frame.number -e lwmq.message.frame_count

Inspect an LmqSwitch Tap
========================

Configure a TCP tap port and start a compatible LwMQ audit listener at its
destination. Capture the TCP link. The tap carries buffers that the switch
copies after screening. The audit listener accepts the tap connection and
decodes the buffers into messages. Wireshark inspects the captured packets
from that connection.

For a local example, follow the walkthrough in the
`LwMQ sample README <https://github.com/axelriet/LwMQ.net/tree/main/samples#screen-and-audit-messages-through-lmqswitch>`_.
See :doc:`../guide/lmqswitch` for tap delivery limits and the in-process
screening hook.
