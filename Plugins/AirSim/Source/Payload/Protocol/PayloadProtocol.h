#pragma once

#include "CoreMinimal.h"
#include <string>

class APawn;
enum class EPayloadOperation : uint8 { Capabilities, Properties, Set, Action };

namespace BeimingPayloadProtocol
{
    inline constexpr int32 ProtocolVersion = 1;

    // 仅限游戏线程。只做查找，绝不重建已失效的旧实例。
    std::string Dispatch(const APawn* Pawn, const std::string& Id, EPayloadOperation Op,
                         const std::string& Body = {}, const std::string& Action = {});
}
