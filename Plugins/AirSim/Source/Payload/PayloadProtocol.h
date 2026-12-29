#pragma once

#include "CoreMinimal.h"
#include <string>

class APawn;
enum class EPayloadOperation : uint8 { Capabilities, Properties, Set, Action };

namespace BeimingPayloadProtocol
{
    // Game thread. Lookup only, never re-create a stale instance.
    std::string Dispatch(const APawn* Pawn, const std::string& Id, EPayloadOperation Op,
                         const std::string& Body = {}, const std::string& Action = {});
}
