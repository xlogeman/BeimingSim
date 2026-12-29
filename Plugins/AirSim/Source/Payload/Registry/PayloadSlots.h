#pragma once

#include "CoreMinimal.h"

// 蓝图挂架组件保持挂接，关闭 Simulate Physics。顺序与 UI 一致。
namespace AirSimPayload
{
    static const TCHAR* kSlotNames[] = { TEXT("socket_left"), TEXT("socket_right") };
    static const int32 kSlotCount = sizeof(kSlotNames) / sizeof(kSlotNames[0]);
}
