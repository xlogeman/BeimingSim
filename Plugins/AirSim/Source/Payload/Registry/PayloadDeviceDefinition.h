#pragma once

#include "CoreMinimal.h"

class UPayloadDeviceBase;

namespace AirSimPayload
{
    struct FDeviceDefinition
    {
        const TCHAR* mesh_name;
        float mass_kg;
        const TCHAR* display_name; // UI 显示名, 空串时回退 mesh_name
        // RPC 分类与型号 ID 不依赖 UE 路径和显示名。
        const TCHAR* type;
        const TCHAR* device_id;
        const TCHAR* asset_path;   // /Game/... 资产路径, 空串 = 不进可装清单
        UPayloadDeviceBase* (*CreateBehavior)(UObject* Outer) = nullptr;
        bool follow_gimbal = false;
    };
}
