/*++

Copyright (c) Axel Rietschin Software Development, LLC
SPDX-License-Identifier: MIT

Module Name:

    api-lwmq-messaging-wireformat.hpp

Abstract:

    Published message wire types.

Author:

    Axel Rietschin (02-Dec-2026)

Environment:

    User Mode.

--*/

#pragma once

#include <api-lwmq-messaging-wireformat.h>
#include <api-lwmq-common.hpp>

namespace lwmq::wire
{

using Header = LMQ_WIREHEADER;

enum class SegmentType : BYTE
{
    SingleFrameMessage = LMQ_SEGMENTTYPE_SINGLEFRAMEMESSAGE,
    MessageHeader = LMQ_SEGMENTTYPE_MESSAGEHEADER,
    DataFrame = LMQ_SEGMENTTYPE_DATAFRAME,
    ControlMessage = LMQ_SEGMENTTYPE_CONTROLMESSAGE
};

[[nodiscard]] inline constexpr
SegmentType
Type (
    BYTE HeaderByte
    ) noexcept
{
    return static_cast<SegmentType>(HeaderByte & 0x03);
}
}
