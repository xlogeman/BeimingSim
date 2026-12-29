#pragma once

#include "Payload/Core/PayloadCapabilities.h"
#include <string>

namespace BeimingPayloadProtocol
{
    using FDefinitions = TMap<FString, FPayloadPropertyDefinition>;

    std::string ResultJson(FPayloadResult Result);
    std::string PropertiesJson(const FPayloadValues& Values);
    std::string CapabilitiesJson(const FPayloadCapabilities& Caps);
    FPayloadResult DecodeValues(const std::string& Body, const FDefinitions& Definitions,
                                bool bAction, FPayloadValues& Values);
}
