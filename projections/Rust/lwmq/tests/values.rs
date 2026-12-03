use lwmq::{Entropy, Error, Hash, HmacTag, Key, Status, sys};
use std::mem::{align_of, size_of};

#[test]
fn aligned_values_preserve_the_sdk_representation() {
    assert_eq!((size_of::<Key>(), align_of::<Key>()), (16, 16));
    assert_eq!((size_of::<Hash>(), align_of::<Hash>()), (16, 16));
    assert_eq!((size_of::<Entropy>(), align_of::<Entropy>()), (16, 16));
    assert_eq!((size_of::<HmacTag>(), align_of::<HmacTag>()), (16, 16));
    assert_eq!(size_of::<sys::LMQ_HMAC_CONTEXT>(), 160);
    assert_eq!(align_of::<sys::LMQ_HMAC_CONTEXT>(), 16);
    let bytes = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15];
    assert_eq!(Key::from_bytes(bytes).to_bytes(), bytes);
    assert_eq!(Hash::from_bytes(bytes).to_bytes(), bytes);
}

#[test]
fn success_statuses_and_hresult_bits_are_preserved() {
    assert_eq!(Status::from_hresult(0).unwrap(), Status::OK);
    assert_eq!(Status::from_hresult(1).unwrap(), Status::FALSE);
    let hr = 0x8007_0102_u32 as i32;
    let error = Status::from_hresult(hr).unwrap_err();
    assert_eq!(error.hresult(), hr);
    assert!(error.is_timeout());
    assert_eq!(error.to_string(), "LwMQ error 0x80070102");
    assert!(!Error::INVALID_ARGUMENT.is_timeout());
}

#[test]
fn base64_size_helpers_reject_overflow() {
    assert_eq!(sys::LmqInputSizeToBase64BufferSize(0), Some(0));
    assert_eq!(sys::LmqInputSizeToBase64BufferSize(1), Some(4));
    assert_eq!(sys::LmqInputSizeToBase64BufferSize(3), Some(4));
    assert_eq!(sys::LmqInputSizeToBase64BufferSize(4), Some(8));
    assert_eq!(sys::LmqInputSizeToBase64BufferSize(usize::MAX), None);
    assert_eq!(sys::LmqBase64BufferSizeToMaxOutputSize(usize::MAX), None);
}

#[test]
fn wire_bit_fields_preserve_the_published_header_bits() {
    let mut header = sys::_LMQ_WIREHEADER__LMQ_WIREHEADER_SINGLEFRAMEMESSAGEHEADER::default();
    header.set_Type(sys::LMQ_SEGMENTTYPE_SINGLEFRAMEMESSAGE as u8);
    header.set_HasTimeStamp(1);
    header.set_DataSizeByteCount(3);
    let header = sys::LMQ_WIREHEADER {
        SingleFrameMessageHeader: header,
    };
    // SAFETY: the wire union is one initialized byte; Raw is its byte view.
    assert_eq!(unsafe { header.Raw }, 0x64);
}

#[cfg(feature = "messaging")]
#[test]
fn channel_cardinalities_match_native_values() {
    use lwmq::messaging::ChannelType;
    let pairs = [
        (ChannelType::OneToOne, sys::LMQ_CHANNELTYPE_ONE_TO_ONE),
        (ChannelType::OneToMany, sys::LMQ_CHANNELTYPE_ONE_TO_MANY),
        (ChannelType::ManyToOne, sys::LMQ_CHANNELTYPE_MANY_TO_ONE),
        (ChannelType::ManyToMany, sys::LMQ_CHANNELTYPE_MANY_TO_MANY),
        (
            ChannelType::RawOneToOne,
            sys::LMQ_CHANNELTYPE_RAW_ONE_TO_ONE,
        ),
        (
            ChannelType::RawOneToMany,
            sys::LMQ_CHANNELTYPE_RAW_ONE_TO_MANY,
        ),
        (
            ChannelType::RawManyToOne,
            sys::LMQ_CHANNELTYPE_RAW_MANY_TO_ONE,
        ),
        (
            ChannelType::RawManyToMany,
            sys::LMQ_CHANNELTYPE_RAW_MANY_TO_MANY,
        ),
    ];
    for (rust, native) in pairs {
        assert_eq!(rust as i32, native);
    }
}
