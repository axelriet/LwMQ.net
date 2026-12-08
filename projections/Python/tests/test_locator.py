# SPDX-License-Identifier: MIT
"""Locator and route tests. Native tests require LWMQ_DLL_DIR."""

import base64
import os
import struct
import unittest

from lwmq import LwMQError
from lwmq import locator as loc
from lwmq.locator import Guid

MAGIC = 0x52716D4C


def guid(seed):
    data = bytearray([seed] * 16)
    data[0] = (data[0] + 1) & 0xFF
    return Guid(bytes(data))


def put_hop(node, link, generation, flags, payload):
    return (
        node.data
        + guid(0x70).data
        + link.data
        + struct.pack("<QQII", 1, generation, flags, payload)
    )


def wire(with_reply):
    a, b = guid(0x10), guid(0x11)
    reply_hops = 2 if with_reply else 0
    size = 152 + 72 * (2 + reply_hops)
    data = struct.pack("<IIII", MAGIC, 1, size, 0)
    for identifier in (guid(0x20), guid(0x21), guid(0x22), a, b):
        data += identifier.data
    reply_service, reply_instance = (
        (guid(0x23), guid(0x24)) if with_reply else (Guid.NULL, Guid.NULL)
    )
    data += reply_service.data + reply_instance.data
    data += struct.pack(
        "<IIIIII", int(with_reply), 1024, 512 if with_reply else 0, 2, reply_hops, 0
    )
    send = loc.LINK_SEND | loc.LINK_RELIABLE
    data += put_hop(a, guid(0x30), 1, send, 4096)
    data += put_hop(b, Guid.NULL, 0, 0, 0)
    if with_reply:
        data += put_hop(b, guid(0x31), 1, send, 4096)
        data += put_hop(a, Guid.NULL, 0, 0, 0)
    assert len(data) == size
    return data


def moniker(with_reply, data=None):
    return "lmqroute:1:" + base64.b64encode(data or wire(with_reply)).decode()


class GuidTests(unittest.TestCase):
    def test_guid_keeps_the_windows_layout_and_formats_braced(self):
        value = Guid(bytes([0x78, 0x56, 0x34, 0x12, 0xBC, 0x9A, 0xF0, 0xDE, 1, 2, 3, 4, 5, 6, 7, 8]))
        self.assertEqual(str(value), "{12345678-9abc-def0-0102-030405060708}")
        self.assertTrue(Guid.NULL.is_null)
        self.assertFalse(value.is_null)
        self.assertEqual(Guid(), Guid.NULL)
        with self.assertRaises(ValueError):
            Guid(b"short")

    def test_security_identifier_is_checked_before_the_native_call(self):
        system = bytes([1, 1, 0, 0, 0, 0, 0, 5, 18, 0, 0, 0])
        for sid in (system[:7], bytes([2]) + system[1:], bytes([1, 2]) + system[2:], b""):
            with self.assertRaises(ValueError):
                loc._checked_sid(sid)
        self.assertEqual(len(loc._checked_sid(system)), len(system))

    def test_service_endpoint_must_fit_the_native_record(self):
        info = loc.ServiceInfo(
            service_id=guid(1), instance_id=guid(2), endpoint="x" * 512
        )
        with self.assertRaises(ValueError):
            info._native()
        info.endpoint = "x" * 511
        self.assertEqual(info._native().Endpoint[510], ord("x"))


@unittest.skipUnless(
    os.environ.get("LWMQ_DLL_DIR"),
    "Set LWMQ_DLL_DIR to run against the separately licensed native runtime.",
)
class NativeLocatorTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        from lwmq.messaging import Runtime

        cls.runtime = Runtime()

    @classmethod
    def tearDownClass(cls):
        cls.runtime.close()

    def route(self, with_reply):
        return loc.Route.parse_moniker(self.runtime, moniker(with_reply))

    def test_moniker_round_trips_and_describes_the_route(self):
        with self.route(True) as route:
            info = route.info()
            self.assertEqual(info.service_id, guid(0x21))
            self.assertEqual(info.source_node_id, guid(0x10))
            self.assertEqual(info.destination_node_id, guid(0x11))
            self.assertEqual((info.forward_hop_count, info.reply_hop_count), (2, 2))
            self.assertEqual(info.maximum_payload_bytes, 1024)
            self.assertEqual(info.reply_maximum_payload_bytes, 512)
            self.assertEqual(route.hop(0).node_id, guid(0x10))
            self.assertEqual(route.hop(0, reply_path=True).node_id, guid(0x11))
            with self.assertRaises(LwMQError) as raised:
                route.hop(2)
            self.assertEqual(raised.exception.hresult, loc.ERROR_NO_MORE_ITEMS)
            text = route.moniker()
            self.assertTrue(text.startswith("lmqroute:1:"))
            with loc.Route.parse_moniker(self.runtime, text) as again:
                self.assertEqual(again.info(), info)

    def test_corrupt_moniker_is_rejected(self):
        data = bytearray(wire(False))
        data[0] ^= 0xFF
        with self.assertRaises(LwMQError):
            loc.Route.parse_moniker(self.runtime, moniker(False, bytes(data)))
        with self.assertRaises(LwMQError):
            loc.Route.parse_moniker(self.runtime, "not a moniker")

    def test_next_hop_walks_the_path(self):
        with self.route(False) as route:
            first = route.next_hop(guid(0x10))
            self.assertFalse(first.destination)
            self.assertEqual(first.next_node_id, guid(0x11))
            self.assertEqual(first.hop.maximum_payload_bytes, 4096)
            last = route.next_hop(guid(0x11))
            self.assertTrue(last.destination)
            self.assertTrue(last.next_node_id.is_null)
            with self.assertRaises(LwMQError) as raised:
                route.next_hop(guid(0x55))
            self.assertEqual(raised.exception.hresult, loc.ERROR_NOT_FOUND)

    def test_envelope_round_trips_with_a_payload(self):
        with self.route(True) as route:
            message_id, correlation_id = guid(0x40), guid(0x41)
            envelope = route.write_envelope(
                message_id=message_id, correlation_id=correlation_id
            )
            buffer = envelope + b"payload"
            parsed = loc.Route.parse_envelope(self.runtime, buffer)
            with parsed.route:
                self.assertFalse(parsed.reply_path)
                self.assertEqual(parsed.message_id, message_id)
                self.assertEqual(parsed.correlation_id, correlation_id)
                self.assertEqual(parsed.payload_offset, len(envelope))
                self.assertEqual(buffer[parsed.payload_offset :], b"payload")
                self.assertEqual(parsed.route.info(), route.info())
            reply = loc.Route.parse_envelope(
                self.runtime, route.write_envelope(reply_path=True, correlation_id=message_id)
            )
            with reply.route:
                self.assertTrue(reply.reply_path)
                self.assertFalse(reply.message_id.is_null)
            with self.assertRaises(LwMQError):
                loc.Route.parse_envelope(self.runtime, buffer[:8])

    def test_reply_envelope_needs_a_reply_path(self):
        with self.route(False) as route:
            with self.assertRaises(LwMQError) as raised:
                route.write_envelope(reply_path=True)
            self.assertEqual(raised.exception.hresult, loc.ERROR_NOT_FOUND)

    def test_routed_message_carries_the_route_in_frame_zero(self):
        with self.route(True) as route:
            correlation = guid(0x42)
            with route.create_message(
                self.runtime, reply_path=True, correlation_id=correlation
            ) as message:
                message.append(b"body")
                self.assertEqual(len(message.frames), 2)
                routed = loc.Route.from_message(self.runtime, message)
                with routed.route:
                    self.assertTrue(routed.reply_path)
                    self.assertEqual(routed.correlation_id, correlation)
                    self.assertEqual(routed.route.info(), route.info())

    def test_closed_route_rejects_use(self):
        route = self.route(False)
        route.close()
        with self.assertRaises(ValueError):
            route.info()

    def test_connect_to_a_missing_endpoint_fails_without_a_handle(self):
        with self.assertRaises(LwMQError):
            loc.Locator(
                self.runtime,
                "LwMQ.Python.Missing.%d" % os.getpid(),
                timeout=0.5,
            )


if __name__ == "__main__":
    unittest.main()
