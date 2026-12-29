#pragma once

#include "CoreMinimal.h"
#include <string>

class APawn;
enum class EPayloadOperation : uint8 { Capabilities, Properties, Set, Action };

namespace BeimingPayloadProtocol
{
    inline constexpr int32 ProtocolVersion = 1;

    // Game thread. Lookup only, never re-create a stale instance.
    std::string Dispatch(const APawn* Pawn, const std::string& Id, EPayloadOperation Op,
                         const std::string& Body = {}, const std::string& Action = {});
}
