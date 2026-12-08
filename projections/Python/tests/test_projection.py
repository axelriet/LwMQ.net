# SPDX-License-Identifier: MIT
"""Run with unittest; native tests require LWMQ_DLL_DIR and never hide load errors."""

import copy
import ctypes as C
import gc
import hashlib
import os
import socket
import tempfile
import threading
import unittest
import uuid
import weakref
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from lwmq import (
    FALSE,
    Key,
    LwMQError,
    cache,
    compression,
    files,
    hashing,
    raw,
    storage,
    time,
)
from lwmq._core import check, input_bytes, timeout_ms, wide
from lwmq.messaging import (
    Channel,
    ChannelType,
    Direction,
    Message,
    Role,
    Runtime,
    TransportOptions,
)


def tcp():
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        return "tcp://127.0.0.1:" + str(sock.getsockname()[1])


class ValueTests(unittest.TestCase):
    def test_all_native_layouts_and_alignment(self):
        raw.check_layouts()
        for name in ("LMQ_KEY", "LMQ_HASH", "LMQ_HMAC", "LMQ_HMAC_CONTEXT"):
            value = raw.aligned_value(getattr(raw, name))
            self.assertEqual(C.addressof(value) % 16, 0)

    def test_success_status_is_preserved(self):
        self.assertEqual(check(1), FALSE)
        with self.assertRaises(LwMQError) as error:
            check(C.c_int32(0x80070102).value)
        self.assertTrue(error.exception.is_timeout)
        self.assertEqual(error.exception.hresult, 0x80070102)

    def test_binary_arguments_require_buffers(self):
        with self.assertRaises(TypeError):
            input_bytes(4096)
        with self.assertRaises(TypeError):
            Key(16)
        self.assertEqual(input_bytes(memoryview(b"bytes"))[0], b"bytes")

    def test_timeout_conversions(self):
        self.assertEqual(timeout_ms(None), 0xFFFFFFFF)
        self.assertEqual(timeout_ms(0.00001), 1)
        for value in (-1, float("inf"), float("nan"), 4294967.295):
            with self.assertRaises(ValueError):
                timeout_ms(value)

    def test_key_and_unicode_validation(self):
        source = bytearray(range(16))
        key = Key(source)
        source[0] = 255
        self.assertEqual(bytes(key), bytes(range(16)))
        with self.assertRaises(ValueError):
            Key(b"short")
        with self.assertRaises(ValueError):
            wide("path\0suffix")
        self.assertEqual(
            bytes(wide("A\U0001f310")), "A\U0001f310\0".encode("utf-16-le")
        )

    def test_wire_bit_fields_and_checked_helpers(self):
        for name, fields in raw._MODEL["bitfields"].items():
            value = getattr(raw, name)()
            for field, bits in fields.items():
                maximum = (1 << bits["width"]) - 1
                setattr(value, field, maximum)
                self.assertEqual(getattr(value, field), maximum)
                self.assertEqual(
                    (value._bitfield_1 >> bits["offset"]) & maximum, maximum
                )
                with self.assertRaises(ValueError):
                    setattr(value, field, maximum + 1)
        self.assertEqual(raw.LmqInputSizeToBase64BufferSize(3), 4)
        self.assertEqual(raw.LmqBase64BufferSizeToMaxOutputSize(4), 3)
        with self.assertRaises(OverflowError):
            raw.LmqInputSizeToBase64BufferSize(1 << 64)

    def test_generated_surface(self):
        self.assertEqual(len(raw._MODEL["functions"]), 163)
        for item in raw._MODEL["constants"]:
            self.assertEqual(getattr(raw, item["name"]), item["value"])


@unittest.skipUnless(
    os.environ.get("LWMQ_DLL_DIR"),
    "Set LWMQ_DLL_DIR to run against the separately licensed native runtime.",
)
class NativeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.api = raw.NativeLibrary()

    def test_all_published_exports_resolve(self):
        self.assertEqual(len(self.api.exports), 163)
        for name in self.api.exports:
            self.assertTrue(callable(getattr(self.api, name)), name)

    def test_ipc_direct_empty_frame_and_timestamp(self):
        descriptor = f"ipc+direct://py-test-{uuid.uuid4().hex}"
        kind = ChannelType.IPC_DIRECT_ONE_TO_ONE
        with Runtime(self.api) as runtime, Channel(runtime, kind) as reader, Channel(
            runtime, kind
        ) as writer:
            reader.add_ipc_direct_transport(descriptor, 8, Direction.RECEIVE)
            writer.add_ipc_direct_transport(descriptor, 8, Direction.SEND)
            sender = writer.add_ipc_direct_sender()
            reader.open(Role.SERVER)
            writer.open(Role.CLIENT, receive=False)
            sender.write(b"", timestamp=42)
            empty = reader.read_ipc_direct()
            self.assertEqual((empty.data, empty.timestamp), (b"", 42))
            sender.write(b"next", timestamp=43)
            (frame,) = reader.receive().frames
            self.assertEqual((frame.data, frame.timestamp), (b"next", 43))
            self.assertEqual(empty.data, b"")
            with self.assertRaises(LwMQError) as timeout:
                reader.read_ipc_direct(0)
            self.assertTrue(timeout.exception.is_timeout)

            saved = []

            def inspect(payload, timestamp):
                saved.append(payload)
                self.assertEqual((len(payload), payload[0], payload[-1]), (2, 5, 42))
                self.assertEqual(payload.unpack_from("<BB"), (5, 42))
                self.assertEqual(payload.unpack_from("<B", 1), (42,))
                self.assertEqual(timestamp, 44)
                with self.assertRaises(TypeError):
                    memoryview(payload)
                with self.assertRaises(TypeError):
                    copy.copy(payload)
                with self.assertRaises(TypeError):
                    payload.__getstate__()
                with self.assertRaises(IndexError):
                    _ = payload[2]
                with self.assertRaisesRegex(RuntimeError, "outside its IPC Direct visitor"):
                    reader.receive(0)
                with self.assertRaisesRegex(RuntimeError, "outside its IPC Direct visitor"):
                    reader.read_ipc_direct(0)
                with self.assertRaisesRegex(RuntimeError, "outside its IPC Direct visitor"):
                    reader.flush(0)
                with ThreadPoolExecutor(max_workers=1) as worker:
                    with self.assertRaisesRegex(RuntimeError, "inside the receiving visitor"):
                        worker.submit(len, payload).result(timeout=5)

            sender.write(b"\x05*", timestamp=44)
            reader.visit_ipc_direct(inspect)
            with self.assertRaisesRegex(RuntimeError, "inside the receiving visitor"):
                saved[0].unpack_from("<BB")

            def fail(payload, timestamp):
                saved.append(payload)
                self.assertEqual((len(payload), payload.unpack_from("<"), timestamp), (0, (), 45))
                raise ArithmeticError("visitor failed")

            sender.write(b"", timestamp=45)
            with self.assertRaisesRegex(ArithmeticError, "visitor failed"):
                reader.visit_ipc_direct(fail)
            with self.assertRaisesRegex(RuntimeError, "inside the receiving visitor"):
                bytes(saved[1])

            sender.write(b"owned", timestamp=46)
            owned = reader.read_ipc_direct()
            self.assertEqual((owned.data, owned.timestamp), (b"owned", 46))

    def test_hashes_and_encodings(self):
        data = b"123456789"
        self.assertEqual(hashing.crc32(data), 0xCBF43926)
        for function in (hashing.crc16, hashing.crc64, hashing.hash64):
            self.assertEqual(function(data), function(data))
            self.assertNotEqual(function(data), function(data + b"0"))
        self.assertEqual(len(hashing.hash128(data)), 16)
        self.assertEqual(hashing.hex_encode(b"\x00\xfa").upper(), "00FA")
        for value in (b"", b"1", b"12", b"123", bytes(range(256))):
            self.assertEqual(hashing.base64_decode(hashing.base64_encode(value)), value)

    def test_keys_and_process_protection(self):
        key = hashing.random_key()
        self.assertEqual(len(hashing.guid_string(key)), 36)
        self.assertEqual(len(hashing.guid_string(key, braced=True)), 38)
        self.assertEqual(hashing.key_from_data(b"key"), hashing.key_from_data(b"key"))
        self.assertEqual(hashing.key_from_text("key"), hashing.key_from_text("key"))
        self.assertEqual(len(hashing.random_entropy()), 16)
        with hashing.ProtectedKey(key) as protected:
            self.assertEqual(protected.unprotect(), key)
            with hashing.HmacContext(protected) as a, hashing.HmacContext(key) as b:
                tag = a.compute(b"authenticated")
                self.assertEqual(tag, b.compute(b"authenticated"))
                b.verify(b"authenticated", tag)
                with self.assertRaises(LwMQError):
                    b.verify(b"tampered", tag)
        self.assertEqual(bytes(protected._key), bytes(16))
        self.assertEqual(bytes(a._context), bytes(160))
        with self.assertRaises(ValueError):
            protected.unprotect()

    def test_key_finalizer_erases_storage(self):
        owner = hashing.ProtectedKey(hashing.random_key())
        backing = owner._key
        reference = weakref.ref(owner)
        del owner
        gc.collect()
        self.assertIsNone(reference())
        self.assertEqual(bytes(backing), bytes(16))

    def test_cache_and_segmented_cache(self):
        for type_ in (cache.Cache, cache.SegmentedCache):
            with self.subTest(type_=type_.__name__):
                with type_(
                    cache.CacheOptions(entries=128, encrypted=True, metrics=True)
                ) as store:
                    key = hashing.random_key()
                    entropy = hashing.random_entropy()
                    store.insert(key, b"cache value", entropy=entropy)
                    self.assertEqual(store.value_size(key), 11)
                    self.assertEqual(store.get(key, entropy=entropy), b"cache value")
                    store.metrics()
                    store.remove(key)
                    with self.assertRaises(LwMQError):
                        store.get(key)
                    store.clear()
                with self.assertRaises(ValueError):
                    store.get(key)

    def test_cache_multiproducer(self):
        with cache.Cache(cache.CacheOptions(entries=128)) as store:
            errors = []

            def worker():
                try:
                    for index in range(16):
                        key = hashing.random_key()
                        value = str(index).encode()
                        store.insert(key, value)
                        self.assertEqual(store.get(key), value)
                except BaseException as error:  # noqa: BLE001 -- collect worker failures in the test thread.
                    errors.append(error)

            workers = [threading.Thread(target=worker) for _ in range(4)]
            for worker in workers:
                worker.start()
            for worker in workers:
                worker.join(10)
            self.assertTrue(all(not worker.is_alive() for worker in workers))
            self.assertEqual(errors, [])

    def test_compression_blobs_and_workspaces(self):
        data = b"compressible payload" * 512
        for algorithm in compression.Compression:
            with self.subTest(algorithm=algorithm):
                with compression.CompressedData(data, algorithm) as blob:
                    self.assertEqual(blob.original_size, len(data))
                    self.assertEqual(len(blob.to_bytes()), blob.size)
                    self.assertEqual(blob.decompress(), data)
                with compression.Workspace(algorithm) as workspace:
                    encoded = workspace.compress(data, capacity=len(data) * 2 + 4096)
                self.assertEqual(
                    compression.decompress(encoded, algorithm, capacity=len(data)), data
                )

    def test_persistent_store(self):
        with tempfile.TemporaryDirectory(prefix="lwmq-python-") as folder:
            path = Path(folder) / "unicode-\u03bb.kv"
            key = hashing.random_key()
            with storage.Store(path) as store:
                store.insert(key, b"persistent" * 100, storage.Compression.LZ4)
                self.assertEqual(store.get(key), b"persistent" * 100)
            with storage.Store(path, storage.StoreOptions(read_only=True)) as store:
                self.assertEqual(store.value_size(key), 1000)
                self.assertEqual(store.get(key), b"persistent" * 100)

    def test_files_borrowed_provider_and_cleanup(self):
        with tempfile.TemporaryDirectory(prefix="lwmq-python-") as folder:
            path = Path(folder) / "unicode-\u03bb.bin"
            path.write_bytes(b"file contents")
            self.assertEqual(files.size(path), 13)
            expected = hashlib.sha256(b"file contents").digest()
            self.assertEqual(files.hash_file(path), (expected, 13))
            with files.CryptoProvider() as provider:
                handle = provider.handle
                self.assertEqual(files.hash_file(path, provider=handle), (expected, 13))
                self.assertEqual(
                    files.hash_file(path, provider=provider), (expected, 13)
                )
                self.assertEqual(provider.hash(path), (expected, 13))
                self.assertEqual(provider.handle, handle)
            statistics = files.cleanup(folder, "*.bin")
            self.assertEqual(statistics.FilesRemoved, 1)
            self.assertFalse(path.exists())

    def test_timing(self):
        then = time.tick()
        now = time.tick()
        self.assertGreaterEqual(time.elapsed_ns(then, now), 0)
        self.assertGreaterEqual(time.elapsed_ns(then), 0)
        self.assertEqual(time.elapsed_filetime(10_000_000, 30_000_000), 20_000_000)

    def round_trip(self, uri, options):
        with (
            Runtime() as runtime,
            Channel(runtime) as server,
            Channel(runtime) as client,
        ):
            server.add_transport(uri, options)
            client.add_transport(uri, options)
            queue = client.add_sender()
            reply = server.add_sender()
            with Message(runtime) as message:
                message.append(b"header", 42)
                message.append(b"\x37" * 2048)
                with self.assertRaises(ValueError):
                    queue.post(message)
                self.assertEqual(message.frames[0].data, b"header")
                server.open(Role.SERVER)
                client.open(Role.CLIENT)
                queue.post(message)
                with self.assertRaises(ValueError):
                    message.append(b"closed")
            client.flush(5)
            received = server.receive()
            self.assertEqual(len(received.frames), 2)
            self.assertEqual(received.frames[0].timestamp, 42)
            self.assertEqual(received.frames[1].data, b"\x37" * 2048)
            with received.to_message(runtime) as message:
                reply.post(message)
            self.assertEqual(client.receive(), received)
            with self.assertRaises(LwMQError) as error:
                server.receive(0)
            self.assertTrue(error.exception.is_timeout)
            self.assertEqual(client.failure_status().SendFailure, 0)
            client.statistics()

    def test_inproc_messages_ownership_and_reply(self):
        self.round_trip(
            "inproc://python-" + uuid.uuid4().hex, TransportOptions.in_process()
        )

    def test_tcp_messages_ownership_and_reply(self):
        self.round_trip(tcp(), TransportOptions())

    def test_runtime_is_retained_by_children(self):
        runtime = Runtime()
        message = Message(runtime)
        channel = Channel(runtime)
        runtime.close()
        message.append(b"after runtime owner closed")
        message.close()
        channel.close()
        self.assertEqual(runtime._state.references, 0)

    def test_raw_buffers_unused_return_and_duplex(self):
        with (
            Runtime() as runtime,
            Channel(runtime, ChannelType.RAW_ONE_TO_ONE) as a,
            Channel(runtime, ChannelType.RAW_ONE_TO_ONE) as b,
        ):
            uri = tcp()
            options = TransportOptions(4096, 2, 2)
            server, client = (
                a.add_transport(uri, options),
                b.add_transport(uri, options),
            )
            a.open(Role.SERVER, receive=False)
            b.open(Role.CLIENT, receive=False)
            for _ in range(8):
                with client.get_buffer():
                    pass
            with client.get_buffer() as output:
                with self.assertRaises(RuntimeError):
                    b.close()
                output.write(b"ping")
                with self.assertRaises(ValueError):
                    output.send(5)
                output.send()
            with server.receive_buffer() as received, server.get_buffer() as output:
                self.assertEqual(received.read(), b"ping")
                output.write(b"pong")
                output.send(erase=True)
            with client.receive_buffer() as received:
                self.assertEqual(received.read(), b"pong")

    def test_multiproducer_messages(self):
        with (
            Runtime() as runtime,
            Channel(runtime) as server,
            Channel(runtime) as client,
        ):
            uri = "inproc://python-" + uuid.uuid4().hex
            server.add_transport(uri, TransportOptions.in_process(Direction.RECEIVE))
            client.add_transport(uri, TransportOptions.in_process(Direction.SEND))
            sender = client.add_sender()
            server.open(Role.SERVER)
            client.open(Role.CLIENT, receive=False)
            errors = []

            def produce(index):
                try:
                    for _ in range(32):
                        with Message(runtime) as message:
                            message.append(bytes([index]))
                            sender.post(message)
                except BaseException as error:  # noqa: BLE001 -- report worker failures in the test thread.
                    errors.append(error)

            workers = [threading.Thread(target=produce, args=(i,)) for i in range(4)]
            for worker in workers:
                worker.start()
            try:
                counts = [0] * 4
                for _ in range(128):
                    counts[server.receive(5).frames[0].data[0]] += 1
                self.assertEqual(counts, [32] * 4)
            finally:
                for worker in workers:
                    worker.join(10)
            self.assertEqual(errors, [])

    def test_mixed_protocol_many_to_many(self):
        with tempfile.TemporaryDirectory(prefix="lwmq-relay-") as folder:
            uris = [
                tcp(),
                "npipe://python-" + uuid.uuid4().hex,
                "unix://" + str(Path(folder) / "peer.sock"),
            ]
            with (
                Runtime() as runtime,
                Channel(runtime, ChannelType.MANY_TO_MANY) as relay,
            ):
                peers = []
                try:
                    senders = []
                    for uri in uris:
                        relay.add_transport(uri)
                        peer = Channel(runtime)
                        peers.append(peer)
                        peer.add_transport(uri)
                        senders.append(peer.add_sender())
                    local = relay.add_sender()
                    relay.open(Role.SERVER, receive=False)
                    for peer in peers:
                        peer.open(Role.CLIENT)
                    with Message(runtime) as message:
                        message.append(b"from ingress")
                        senders[0].post(message)
                    for peer in peers[1:]:
                        self.assertEqual(peer.receive().frames[0].data, b"from ingress")
                    with self.assertRaises(LwMQError) as error:
                        peers[0].receive(0)
                    self.assertTrue(error.exception.is_timeout)
                    with Message(runtime) as message:
                        message.append(b"local broadcast")
                        local.post(message)
                    for peer in peers:
                        self.assertEqual(
                            peer.receive().frames[0].data, b"local broadcast"
                        )
                finally:
                    for peer in reversed(peers):
                        peer.close()

    def test_native_by_value_callback_abi(self):
        key = hashing.random_key().native()
        seen, failures = [], []

        @raw.PLMQ_CACHECALLBACK
        def callback(
            cache_, cookie, value, size, context, miss, eviction, error, flags, ttl
        ):
            try:
                self.assertEqual(bytes(value), bytes(key))
                seen.append(bool(eviction))
                if eviction:
                    return 0
                data = C.create_string_buffer(b"fill", 4)
                return self.api.LmqAddCacheEntryFromCallback(
                    cache_, cookie, data, 4, None, 0, 0.0
                )
            except BaseException as failure:  # noqa: BLE001 -- exceptions must not cross a native callback boundary.
                failures.append(failure)
                return C.c_int32(0x8000FFFF).value

        parameters = raw.LMQ_CACHEPARAMETERS()
        parameters.ParametersSize = C.sizeof(parameters)
        parameters.CacheType = 2
        parameters.CacheFlags = 0x300
        parameters.MaxCacheEntries = 8
        parameters.Callback = callback
        parameters.ExpectedAvgCompressedSizeFactor = 1
        handle = raw.LMQ_CACHE()
        check(self.api.LmqCreateCache(C.byref(parameters), C.byref(handle)))
        try:
            output = C.create_string_buffer(4)
            size = raw.SIZE_T(4)
            check(
                self.api.LmqRetrieveCacheEntry(
                    handle, C.byref(key), output, C.byref(size), None, None
                )
            )
            self.assertEqual(output.raw, b"fill")
        finally:
            check(self.api.LmqDestroyCache(C.byref(handle)))
        self.assertEqual(failures, [])
        self.assertEqual(seen, [False, True])


if __name__ == "__main__":
    unittest.main()
