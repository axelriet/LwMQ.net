#![cfg(feature = "locator")]
use lwmq::locator::*;
use lwmq::{Error, messaging::Timestamp};

const ERROR_NO_MORE_ITEMS: i32 = 0x8007_0103_u32 as i32;
const ERROR_NOT_FOUND: i32 = 0x8007_0490_u32 as i32;

fn guid(seed: u8) -> Guid {
    let mut bytes = [seed; 16];
    bytes[0] = bytes[0].wrapping_add(1);
    Guid::from_bytes(bytes)
}

#[test]
fn guid_keeps_the_windows_layout_and_formats_braced() {
    let value = Guid::from_bytes([
        0x78, 0x56, 0x34, 0x12, 0xbc, 0x9a, 0xf0, 0xde, 1, 2, 3, 4, 5, 6, 7, 8,
    ]);
    assert_eq!(value.to_string(), "{12345678-9abc-def0-0102-030405060708}");
    assert!(Guid::NULL.is_null());
    assert!(!value.is_null());
    assert_eq!(Guid::default(), Guid::NULL);
}

#[test]
fn security_identifier_is_checked_before_the_native_call() {
    let sid_system = [1u8, 1, 0, 0, 0, 0, 0, 5, 18, 0, 0, 0];
    // Too short, wrong revision, and a subauthority count that does not match the length.
    for sid in [
        &sid_system[..7],
        &[2u8, 1, 0, 0, 0, 0, 0, 5, 18, 0, 0, 0][..],
        &[1u8, 2, 0, 0, 0, 0, 0, 5, 18, 0, 0, 0][..],
        &[][..],
    ] {
        let error = Locator::connect_as(None, None, sid).unwrap_err();
        assert_eq!(error, Error::INVALID_ARGUMENT);
    }
}

#[cfg(feature = "runtime-tests")]
mod runtime {
    use super::*;
    use lwmq::messaging::Runtime;
    use std::time::Duration;

    const MAGIC: u32 = 0x5271_6d4c;
    const BASE64: &[u8; 64] = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

    fn base64(data: &[u8]) -> String {
        let mut text = String::new();
        for chunk in data.chunks(3) {
            let value = chunk
                .iter()
                .enumerate()
                .fold(0u32, |acc, (index, byte)| acc | (u32::from(*byte) << (16 - 8 * index)));
            for index in 0..4 {
                if index <= chunk.len() {
                    text.push(char::from(BASE64[((value >> (18 - 6 * index)) & 63) as usize]));
                } else {
                    text.push('=');
                }
            }
        }
        text
    }

    struct Hop {
        node: Guid,
        link: Guid,
        generation: u64,
        flags: u32,
        payload: u32,
    }

    fn put_hop(wire: &mut Vec<u8>, hop: &Hop) {
        wire.extend_from_slice(&hop.node.to_bytes());
        wire.extend_from_slice(&guid(0x70).to_bytes());
        wire.extend_from_slice(&hop.link.to_bytes());
        wire.extend_from_slice(&1u64.to_le_bytes());
        wire.extend_from_slice(&hop.generation.to_le_bytes());
        wire.extend_from_slice(&hop.flags.to_le_bytes());
        wire.extend_from_slice(&hop.payload.to_le_bytes());
    }

    /// A route from node A to node B, with a reply path from B to A when asked.
    fn wire(with_reply: bool) -> Vec<u8> {
        let (a, b) = (guid(0x10), guid(0x11));
        let reply_hops: u32 = if with_reply { 2 } else { 0 };
        let size = 152 + 72 * (2 + reply_hops);
        let mut wire = Vec::new();
        wire.extend_from_slice(&MAGIC.to_le_bytes());
        wire.extend_from_slice(&1u32.to_le_bytes());
        wire.extend_from_slice(&size.to_le_bytes());
        wire.extend_from_slice(&0u32.to_le_bytes());
        for id in [guid(0x20), guid(0x21), guid(0x22), a, b] {
            wire.extend_from_slice(&id.to_bytes());
        }
        let (reply_service, reply_instance) = if with_reply {
            (guid(0x23), guid(0x24))
        } else {
            (Guid::NULL, Guid::NULL)
        };
        wire.extend_from_slice(&reply_service.to_bytes());
        wire.extend_from_slice(&reply_instance.to_bytes());
        wire.extend_from_slice(&u32::from(with_reply).to_le_bytes());
        wire.extend_from_slice(&1024u32.to_le_bytes());
        wire.extend_from_slice(&(if with_reply { 512u32 } else { 0 }).to_le_bytes());
        wire.extend_from_slice(&2u32.to_le_bytes());
        wire.extend_from_slice(&reply_hops.to_le_bytes());
        wire.extend_from_slice(&0u32.to_le_bytes());
        let send = link::SEND | link::RELIABLE;
        put_hop(
            &mut wire,
            &Hop { node: a, link: guid(0x30), generation: 1, flags: send, payload: 4096 },
        );
        put_hop(
            &mut wire,
            &Hop { node: b, link: Guid::NULL, generation: 0, flags: 0, payload: 0 },
        );
        if with_reply {
            put_hop(
                &mut wire,
                &Hop { node: b, link: guid(0x31), generation: 1, flags: send, payload: 4096 },
            );
            put_hop(
                &mut wire,
                &Hop { node: a, link: Guid::NULL, generation: 0, flags: 0, payload: 0 },
            );
        }
        assert_eq!(wire.len(), size as usize);
        wire
    }

    fn route(with_reply: bool) -> Route {
        let moniker = format!("lmqroute:1:{}", base64(&wire(with_reply)));
        Route::parse_moniker(moniker).unwrap()
    }

    #[test]
    fn moniker_round_trips_and_describes_the_route() {
        let _runtime = Runtime::initialize().unwrap();
        let route = route(true);
        let info = route.info().unwrap();
        assert_eq!(info.service_id, guid(0x21));
        assert_eq!(info.source_node_id, guid(0x10));
        assert_eq!(info.destination_node_id, guid(0x11));
        assert_eq!((info.forward_hop_count, info.reply_hop_count), (2, 2));
        assert_eq!(info.maximum_payload_bytes, 1024);
        assert_eq!(info.reply_maximum_payload_bytes, 512);
        assert_eq!(route.hop(false, 0).unwrap().node_id, guid(0x10));
        assert_eq!(route.hop(true, 0).unwrap().node_id, guid(0x11));
        assert_eq!(
            route.hop(false, 2).unwrap_err().hresult(),
            ERROR_NO_MORE_ITEMS
        );
        let moniker = route.moniker().unwrap();
        assert!(moniker.to_string_lossy().starts_with("lmqroute:1:"));
        let again = Route::parse_moniker(&moniker).unwrap();
        assert_eq!(again.info().unwrap(), info);
        assert!(route.close().is_ok());
    }

    #[test]
    fn corrupt_moniker_is_rejected() {
        let _runtime = Runtime::initialize().unwrap();
        let mut wire = wire(false);
        wire[0] ^= 0xff;
        let moniker = format!("lmqroute:1:{}", base64(&wire));
        assert!(Route::parse_moniker(moniker).is_err());
        assert!(Route::parse_moniker("not a moniker").is_err());
    }

    #[test]
    fn next_hop_walks_the_path() {
        let _runtime = Runtime::initialize().unwrap();
        let route = route(false);
        let first = route.next_hop(guid(0x10), false).unwrap();
        assert!(!first.destination);
        assert_eq!(first.next_node_id, guid(0x11));
        assert_eq!(first.hop.maximum_payload_bytes, 4096);
        let last = route.next_hop(guid(0x11), false).unwrap();
        assert!(last.destination);
        assert!(last.next_node_id.is_null());
        assert_eq!(
            route.next_hop(guid(0x55), false).unwrap_err().hresult(),
            ERROR_NOT_FOUND
        );
    }

    #[test]
    fn envelope_round_trips_with_a_payload() {
        let _runtime = Runtime::initialize().unwrap();
        let route = route(true);
        let (message_id, correlation_id) = (guid(0x40), guid(0x41));
        let mut buffer = route
            .write_envelope(false, Some(message_id), Some(correlation_id))
            .unwrap();
        let envelope = buffer.len();
        buffer.extend_from_slice(b"payload");
        let parsed = Route::parse_envelope(&buffer).unwrap();
        assert!(!parsed.reply_path);
        assert_eq!(parsed.message_id, message_id);
        assert_eq!(parsed.correlation_id, correlation_id);
        assert_eq!(parsed.payload_offset, envelope);
        assert_eq!(&buffer[parsed.payload_offset..], b"payload");
        assert_eq!(parsed.route.info().unwrap(), route.info().unwrap());
        let reply = route.write_envelope(true, None, Some(message_id)).unwrap();
        let reply = Route::parse_envelope(&reply).unwrap();
        assert!(reply.reply_path);
        assert!(!reply.message_id.is_null());
        assert!(Route::parse_envelope(&buffer[..8]).is_err());
    }

    #[test]
    fn reply_envelope_needs_a_reply_path() {
        let _runtime = Runtime::initialize().unwrap();
        let route = route(false);
        assert_eq!(
            route.write_envelope(true, None, None).unwrap_err().hresult(),
            ERROR_NOT_FOUND
        );
    }

    #[test]
    fn routed_message_carries_the_route_in_frame_zero() {
        let runtime = Runtime::initialize().unwrap();
        let route = route(true);
        let correlation = guid(0x42);
        let mut message = route
            .create_message(&runtime, true, Some(correlation), 1)
            .unwrap();
        message.append(b"body", Timestamp::None).unwrap();
        assert_eq!(message.frame_count().unwrap(), 2);
        let routed = Route::from_message(&message).unwrap();
        assert!(routed.reply_path);
        assert_eq!(routed.correlation_id, correlation);
        assert_eq!(routed.route.info().unwrap(), route.info().unwrap());
    }

    #[test]
    fn connect_to_a_missing_endpoint_fails_without_a_handle() {
        let _runtime = Runtime::initialize().unwrap();
        let endpoint = std::ffi::OsString::from(format!("LwMQ.Rust.Missing.{}", std::process::id()));
        let result = Locator::connect(Some(&endpoint), Some(Duration::from_millis(500)));
        assert!(result.is_err());
    }
}
