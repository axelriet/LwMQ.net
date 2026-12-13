//! Link/load check: every enabled native export must exist in the runtime.
#![cfg(feature = "runtime-tests")]

#[test]
fn every_enabled_export_links_to_the_native_runtime() {
    #[cfg(feature = "hash")]
    assert!(!std::hint::black_box(lwmq::sys::LmqBytesToCrc16 as *const ()).is_null());
    #[cfg(feature = "hash")]
    assert!(!std::hint::black_box(lwmq::sys::LmqBytesToCrc32 as *const ()).is_null());
    #[cfg(feature = "hash")]
    assert!(!std::hint::black_box(lwmq::sys::LmqBytesToCrc64 as *const ()).is_null());
    #[cfg(feature = "hash")]
    assert!(!std::hint::black_box(lwmq::sys::LmqBytesToHash64 as *const ()).is_null());
    #[cfg(feature = "hash")]
    assert!(!std::hint::black_box(lwmq::sys::LmqBytesToHash as *const ()).is_null());
    #[cfg(feature = "hash")]
    assert!(!std::hint::black_box(lwmq::sys::LmqAreEqualHashes as *const ()).is_null());
    #[cfg(feature = "hash")]
    assert!(!std::hint::black_box(lwmq::sys::LmqComputeHMAC as *const ()).is_null());
    #[cfg(feature = "hash")]
    assert!(!std::hint::black_box(lwmq::sys::LmqVerifyHMAC as *const ()).is_null());
    #[cfg(feature = "hash")]
    assert!(!std::hint::black_box(lwmq::sys::LmqInitHMACEx as *const ()).is_null());
    #[cfg(feature = "hash")]
    assert!(!std::hint::black_box(lwmq::sys::LmqComputeHMACEx as *const ()).is_null());
    #[cfg(feature = "hash")]
    assert!(!std::hint::black_box(lwmq::sys::LmqVerifyHMACEx as *const ()).is_null());
    #[cfg(feature = "hash")]
    assert!(!std::hint::black_box(lwmq::sys::LmqDestroyHMACEx as *const ()).is_null());
    #[cfg(feature = "hash")]
    assert!(!std::hint::black_box(lwmq::sys::LmqAreEqualHMACs as *const ()).is_null());
    #[cfg(feature = "hash")]
    assert!(!std::hint::black_box(lwmq::sys::LmqStringToKeyA as *const ()).is_null());
    #[cfg(feature = "hash")]
    assert!(!std::hint::black_box(lwmq::sys::LmqStringToKeyW as *const ()).is_null());
    #[cfg(feature = "hash")]
    assert!(!std::hint::black_box(lwmq::sys::LmqBytesToKey as *const ()).is_null());
    #[cfg(feature = "hash")]
    assert!(!std::hint::black_box(lwmq::sys::LmqMakeRfc4122Key as *const ()).is_null());
    #[cfg(feature = "hash")]
    assert!(!std::hint::black_box(lwmq::sys::LmqMakeEntropy as *const ()).is_null());
    #[cfg(feature = "hash")]
    assert!(!std::hint::black_box(lwmq::sys::LmqProtectKey as *const ()).is_null());
    #[cfg(feature = "hash")]
    assert!(!std::hint::black_box(lwmq::sys::LmqUnprotectKey as *const ()).is_null());
    #[cfg(feature = "hash")]
    assert!(!std::hint::black_box(lwmq::sys::LmqEraseKey as *const ()).is_null());
    #[cfg(feature = "hash")]
    assert!(!std::hint::black_box(lwmq::sys::LmqGuidToStringA as *const ()).is_null());
    #[cfg(feature = "hash")]
    assert!(!std::hint::black_box(lwmq::sys::LmqGuidToStringW as *const ()).is_null());
    #[cfg(feature = "hash")]
    assert!(!std::hint::black_box(lwmq::sys::LmqGuidToBracedStringA as *const ()).is_null());
    #[cfg(feature = "hash")]
    assert!(!std::hint::black_box(lwmq::sys::LmqGuidToBracedStringW as *const ()).is_null());
    #[cfg(feature = "hash")]
    assert!(!std::hint::black_box(lwmq::sys::LmqAreEqualStringGuidsA as *const ()).is_null());
    #[cfg(feature = "hash")]
    assert!(!std::hint::black_box(lwmq::sys::LmqAreEqualStringGuidsW as *const ()).is_null());
    #[cfg(feature = "hash")]
    assert!(!std::hint::black_box(lwmq::sys::LmqBytesToHexStringA as *const ()).is_null());
    #[cfg(feature = "hash")]
    assert!(!std::hint::black_box(lwmq::sys::LmqBytesToHexStringW as *const ()).is_null());
    #[cfg(feature = "hash")]
    assert!(!std::hint::black_box(lwmq::sys::LmqBytesToBase64 as *const ()).is_null());
    #[cfg(feature = "hash")]
    assert!(!std::hint::black_box(lwmq::sys::LmqBase64ToBytes as *const ()).is_null());
    #[cfg(feature = "cache")]
    assert!(!std::hint::black_box(lwmq::sys::LmqCreateCache as *const ()).is_null());
    #[cfg(feature = "cache")]
    assert!(!std::hint::black_box(lwmq::sys::LmqClearCache as *const ()).is_null());
    #[cfg(feature = "cache")]
    assert!(!std::hint::black_box(lwmq::sys::LmqDestroyCache as *const ()).is_null());
    #[cfg(feature = "cache")]
    assert!(!std::hint::black_box(lwmq::sys::LmqGetCacheMetrics as *const ()).is_null());
    #[cfg(feature = "cache")]
    assert!(!std::hint::black_box(lwmq::sys::LmqAddCacheEntry as *const ()).is_null());
    #[cfg(feature = "cache")]
    assert!(!std::hint::black_box(lwmq::sys::LmqAddCacheEntryFromCallback as *const ()).is_null());
    #[cfg(feature = "cache")]
    assert!(!std::hint::black_box(lwmq::sys::LmqRemoveCacheEntry as *const ()).is_null());
    #[cfg(feature = "cache")]
    assert!(!std::hint::black_box(lwmq::sys::LmqLookupCacheEntry as *const ()).is_null());
    #[cfg(feature = "cache")]
    assert!(!std::hint::black_box(lwmq::sys::LmqRetrieveCacheEntry as *const ()).is_null());
    #[cfg(feature = "cache")]
    assert!(
        !std::hint::black_box(lwmq::sys::LmqRetrieveCacheEntryFromCallback as *const ()).is_null()
    );
    #[cfg(feature = "cache")]
    assert!(!std::hint::black_box(lwmq::sys::LmqAdvCacheMemAlloc as *const ()).is_null());
    #[cfg(feature = "cache")]
    assert!(!std::hint::black_box(lwmq::sys::LmqAdvCacheMemFree as *const ()).is_null());
    #[cfg(feature = "cache")]
    assert!(!std::hint::black_box(lwmq::sys::LmqAdvAddCacheExtent as *const ()).is_null());
    #[cfg(feature = "files")]
    assert!(!std::hint::black_box(lwmq::sys::LmqCleanupFiles as *const ()).is_null());
    #[cfg(feature = "files")]
    assert!(!std::hint::black_box(lwmq::sys::LmqGetFileSizeBytes as *const ()).is_null());
    #[cfg(feature = "files")]
    assert!(!std::hint::black_box(lwmq::sys::LmqHashFile as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqInitialize as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqTerminate as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqCreateChannel as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqOpenChannel as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqChannelControl as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqFlushChannel as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqCloseChannel as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqDestroyChannel as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqAddSendQueue as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqQueryTransportBufferLimits as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqAddTransport as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqSetTransportRole as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqTransportControl as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqRawChannelGetBuffer as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqRawChannelSendBuffer as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqRawChannelReceiveBuffer as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqRawChannelDisposeBuffer as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqCreateMessage as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqCreateMessageRef as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqAppendFrame as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqAppendStaticFrame as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqAppendExternalFrame as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqGetFrameCount as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqGetFrameData as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqInitFrameEnumHint as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqQueryMaxInlineFrameSize as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqCreateMessageBarrier as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(
        !std::hint::black_box(lwmq::sys::LmqCreateCallbackMessageBarrier as *const ()).is_null()
    );
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqCreateApcMessageBarrier as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(
        !std::hint::black_box(lwmq::sys::LmqCreateUserWorkItemMessageBarrier as *const ())
            .is_null()
    );
    #[cfg(feature = "messaging")]
    assert!(
        !std::hint::black_box(lwmq::sys::LmqCreateAutoIncrementMessageBarrier as *const ())
            .is_null()
    );
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqPostMessage as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqPostMessageWithTag as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqDestroyUnpostedMessage as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqReceiveMessage as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqWriteIpcDirectMessage as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqReadIpcDirectMessage as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqDisposeReceivedMessage as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqPostMessageBarrier as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqPostMessageBarrierWithTag as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(
        !std::hint::black_box(lwmq::sys::LmqDestroyUnpostedMessageBarrier as *const ()).is_null()
    );
    #[cfg(feature = "cache")]
    assert!(!std::hint::black_box(lwmq::sys::LmqCreateSegmentedCache as *const ()).is_null());
    #[cfg(feature = "cache")]
    assert!(!std::hint::black_box(lwmq::sys::LmqClearSegmentedCache as *const ()).is_null());
    #[cfg(feature = "cache")]
    assert!(!std::hint::black_box(lwmq::sys::LmqDestroySegmentedCache as *const ()).is_null());
    #[cfg(feature = "cache")]
    assert!(!std::hint::black_box(lwmq::sys::LmqGetSegmentedCacheMetrics as *const ()).is_null());
    #[cfg(feature = "cache")]
    assert!(!std::hint::black_box(lwmq::sys::LmqAddSegmentedCacheEntry as *const ()).is_null());
    #[cfg(feature = "cache")]
    assert!(
        !std::hint::black_box(lwmq::sys::LmqAddSegmentedCacheEntryFromCallback as *const ())
            .is_null()
    );
    #[cfg(feature = "cache")]
    assert!(!std::hint::black_box(lwmq::sys::LmqRemoveSegmentedCacheEntry as *const ()).is_null());
    #[cfg(feature = "cache")]
    assert!(!std::hint::black_box(lwmq::sys::LmqLookupSegmentedCacheEntry as *const ()).is_null());
    #[cfg(feature = "cache")]
    assert!(
        !std::hint::black_box(lwmq::sys::LmqRetrieveSegmentedCacheEntry as *const ()).is_null()
    );
    #[cfg(feature = "cache")]
    assert!(
        !std::hint::black_box(lwmq::sys::LmqRetrieveSegmentedCacheEntryFromCallback as *const ())
            .is_null()
    );
    #[cfg(feature = "cache")]
    assert!(!std::hint::black_box(lwmq::sys::LmqAdvSegmentedCacheMemAlloc as *const ()).is_null());
    #[cfg(feature = "cache")]
    assert!(!std::hint::black_box(lwmq::sys::LmqAdvSegmentedCacheMemFree as *const ()).is_null());
    #[cfg(feature = "cache")]
    assert!(!std::hint::black_box(lwmq::sys::LmqAdvSegmentedCacheAddExtent as *const ()).is_null());
    #[cfg(feature = "storage")]
    assert!(!std::hint::black_box(lwmq::sys::LmqOpenKvStore as *const ()).is_null());
    #[cfg(feature = "storage")]
    assert!(!std::hint::black_box(lwmq::sys::LmqAddKvStoreEntry as *const ()).is_null());
    #[cfg(feature = "storage")]
    assert!(!std::hint::black_box(lwmq::sys::LmqLookupKvStoreEntry as *const ()).is_null());
    #[cfg(feature = "storage")]
    assert!(!std::hint::black_box(lwmq::sys::LmqRetrieveKvStoreEntry as *const ()).is_null());
    #[cfg(feature = "storage")]
    assert!(!std::hint::black_box(lwmq::sys::LmqDeleteKvStoreEntry as *const ()).is_null());
    #[cfg(feature = "storage")]
    assert!(!std::hint::black_box(lwmq::sys::LmqCloseKvStore as *const ()).is_null());
    #[cfg(feature = "compression")]
    assert!(
        !std::hint::black_box(lwmq::sys::LmqAllocateCompressionWorkspace as *const ()).is_null()
    );
    #[cfg(feature = "compression")]
    assert!(!std::hint::black_box(lwmq::sys::LmqFreeCompressionWorkspace as *const ()).is_null());
    #[cfg(feature = "compression")]
    assert!(!std::hint::black_box(lwmq::sys::LmqCompressBuffer as *const ()).is_null());
    #[cfg(feature = "compression")]
    assert!(!std::hint::black_box(lwmq::sys::LmqDecompressBuffer as *const ()).is_null());
    #[cfg(feature = "compression")]
    assert!(!std::hint::black_box(lwmq::sys::LmqCompressData as *const ()).is_null());
    #[cfg(feature = "compression")]
    assert!(!std::hint::black_box(lwmq::sys::LmqDecompressData as *const ()).is_null());
    #[cfg(feature = "compression")]
    assert!(!std::hint::black_box(lwmq::sys::LmqGetCompressedDataSize as *const ()).is_null());
    #[cfg(feature = "compression")]
    assert!(!std::hint::black_box(lwmq::sys::LmqFreeCompressedData as *const ()).is_null());
    #[cfg(feature = "time")]
    assert!(!std::hint::black_box(lwmq::sys::LmqTimeElapsed as *const ()).is_null());
    #[cfg(feature = "time")]
    assert!(!std::hint::black_box(lwmq::sys::LmqTimeElapsedNs as *const ()).is_null());
    #[cfg(feature = "time")]
    assert!(!std::hint::black_box(lwmq::sys::LmqTimeElapsedNsSince as *const ()).is_null());
    #[cfg(feature = "time")]
    assert!(!std::hint::black_box(lwmq::sys::LmqGetTickCountNs as *const ()).is_null());
    #[cfg(feature = "locator")]
    assert!(!std::hint::black_box(lwmq::sys::LmqLocatorConnect as *const ()).is_null());
    #[cfg(feature = "locator")]
    assert!(!std::hint::black_box(lwmq::sys::LmqLocatorConnectNamespace as *const ()).is_null());
    #[cfg(feature = "locator")]
    assert!(!std::hint::black_box(lwmq::sys::LmqLocatorConnectEx as *const ()).is_null());
    #[cfg(feature = "locator")]
    assert!(!std::hint::black_box(lwmq::sys::LmqLocatorClose as *const ()).is_null());
    #[cfg(feature = "locator")]
    assert!(!std::hint::black_box(lwmq::sys::LmqLocatorGetNodeInfo as *const ()).is_null());
    #[cfg(feature = "locator")]
    assert!(!std::hint::black_box(lwmq::sys::LmqLocatorRegisterService as *const ()).is_null());
    #[cfg(feature = "locator")]
    assert!(!std::hint::black_box(lwmq::sys::LmqLocatorUpdateService as *const ()).is_null());
    #[cfg(feature = "locator")]
    assert!(!std::hint::black_box(lwmq::sys::LmqLocatorUnregisterService as *const ()).is_null());
    #[cfg(feature = "locator")]
    assert!(!std::hint::black_box(lwmq::sys::LmqLocatorQueryServices as *const ()).is_null());
    #[cfg(feature = "locator")]
    assert!(!std::hint::black_box(lwmq::sys::LmqLocatorGetQueryCount as *const ()).is_null());
    #[cfg(feature = "locator")]
    assert!(!std::hint::black_box(lwmq::sys::LmqLocatorGetQueryService as *const ()).is_null());
    #[cfg(feature = "locator")]
    assert!(!std::hint::black_box(lwmq::sys::LmqLocatorCloseQuery as *const ()).is_null());
    #[cfg(feature = "locator")]
    assert!(!std::hint::black_box(lwmq::sys::LmqLocatorResolveRoute as *const ()).is_null());
    #[cfg(feature = "locator")]
    assert!(!std::hint::black_box(lwmq::sys::LmqRouteGetInfo as *const ()).is_null());
    #[cfg(feature = "locator")]
    assert!(!std::hint::black_box(lwmq::sys::LmqRouteGetHop as *const ()).is_null());
    #[cfg(feature = "locator")]
    assert!(!std::hint::black_box(lwmq::sys::LmqRouteFormatMoniker as *const ()).is_null());
    #[cfg(feature = "locator")]
    assert!(!std::hint::black_box(lwmq::sys::LmqRouteParseMoniker as *const ()).is_null());
    #[cfg(feature = "locator")]
    assert!(!std::hint::black_box(lwmq::sys::LmqRouteClose as *const ()).is_null());
    #[cfg(feature = "locator")]
    assert!(!std::hint::black_box(lwmq::sys::LmqRouteGetNextHop as *const ()).is_null());
    #[cfg(feature = "locator")]
    assert!(!std::hint::black_box(lwmq::sys::LmqRouteWriteEnvelope as *const ()).is_null());
    #[cfg(feature = "locator")]
    assert!(!std::hint::black_box(lwmq::sys::LmqRouteParseEnvelope as *const ()).is_null());
    #[cfg(feature = "locator")]
    assert!(!std::hint::black_box(lwmq::sys::LmqCreateRoutedMessage as *const ()).is_null());
    #[cfg(feature = "locator")]
    assert!(!std::hint::black_box(lwmq::sys::LmqGetMessageRoute as *const ()).is_null());
    #[cfg(feature = "locator")]
    assert!(!std::hint::black_box(lwmq::sys::LmqLocatorRegisterLink as *const ()).is_null());
    #[cfg(feature = "locator")]
    assert!(!std::hint::black_box(lwmq::sys::LmqLocatorUnregisterLink as *const ()).is_null());
    #[cfg(feature = "locator")]
    assert!(!std::hint::black_box(lwmq::sys::LmqLocatorWaitForChange as *const ()).is_null());
    #[cfg(feature = "locator")]
    assert!(!std::hint::black_box(lwmq::sys::LmqLocatorGetGeneration as *const ()).is_null());
    #[cfg(feature = "hash")]
    assert!(!std::hint::black_box(lwmq::sys::LmqBytesToCrc32C as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqGetMessagePeer as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqSetMessagePeer as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqSetMessageExcludedPeer as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqRawChannelGetPeerBuffer as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqRawChannelSendPeerBuffer as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(
        !std::hint::black_box(lwmq::sys::LmqRawChannelReceivePeerBuffer as *const ()).is_null()
    );
    #[cfg(feature = "messaging")]
    assert!(
        !std::hint::black_box(lwmq::sys::LmqRawChannelDisposePeerBuffer as *const ()).is_null()
    );
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqRawChannelNotifyWhenReady as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqRawChannelBroadcast as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqSetMessageTopic as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqGetMessageTopic as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqSubscribeTopic as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqSubscribeTopics as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqUnsubscribeTopic as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqUnsubscribeTopics as *const ()).is_null());
    #[cfg(feature = "messaging")]
    assert!(!std::hint::black_box(lwmq::sys::LmqCopyOutIpcDirectMessage as *const ()).is_null());
    #[cfg(feature = "locator")]
    assert!(!std::hint::black_box(lwmq::sys::LmqLocatorQueryNode as *const ()).is_null());
}
