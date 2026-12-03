#![cfg(all(feature = "runtime-tests", feature = "hash"))]
use lwmq::{Key, Result, hashing};

#[test]
fn crc_standard_vectors_and_hex_encoding() -> Result<()> {
    assert_eq!(hashing::crc16(b"123456789")?, 0xd0db);
    assert_eq!(hashing::crc32(b"123456789")?, 0xcbf4_3926);
    assert_eq!(hashing::crc64(b"123456789")?, 0x995d_c9bb_df19_39fa);
    assert_eq!(
        hashing::encode_hex(&[0, 0xab, 0xff])?.to_ascii_lowercase(),
        "00abff"
    );
    assert!(hashing::hash(b"").is_err());
    Ok(())
}

#[test]
fn base64_padding_and_invalid_input() -> Result<()> {
    for (plain, encoded) in [
        ("", ""),
        ("a", "YQ=="),
        ("ab", "YWI="),
        ("abc", "YWJj"),
        ("abcd", "YWJjZA=="),
    ] {
        assert_eq!(hashing::encode_base64(plain.as_bytes())?, encoded);
        assert_eq!(hashing::decode_base64(encoded)?, plain.as_bytes());
    }
    assert!(hashing::decode_base64("%%%!").is_err());
    assert!(hashing::decode_base64("A").is_err());
    Ok(())
}

#[test]
fn unicode_keys_and_guid_format_lengths() -> Result<()> {
    let text = "Windows / naïve / \u{1f600}";
    assert_eq!(Key::from_text(text)?, Key::from_text(text)?);
    assert!(Key::from_text("embedded\0nul").is_err());
    let key = Key::random()?;
    assert_eq!(key.to_guid_string(false).len(), 36);
    assert_eq!(key.to_guid_string(true).len(), 38);
    Ok(())
}

#[test]
fn authentication_detects_changes_and_protected_keys_match() -> Result<()> {
    let key = Key::random()?;
    let protected = hashing::ProtectedKey::new(&key)?;
    assert_eq!(protected.unprotect()?, key);
    let data = b"Authenticated Rust payload";
    let tag = hashing::compute_hmac(data, &key)?;
    hashing::verify_hmac(data, &key, &tag)?;
    assert!(hashing::verify_hmac(b"Changed Rust payload", &key, &tag).is_err());
    assert_eq!(hashing::compute_hmac_protected(data, &protected)?, tag);
    hashing::verify_hmac_protected(data, &protected, &tag)?;
    let context = hashing::HmacContext::from_protected_key(&protected)?;
    assert_eq!(context.compute(data)?, tag);
    context.verify(data, &tag)?;
    context.close()?;
    Ok(())
}
