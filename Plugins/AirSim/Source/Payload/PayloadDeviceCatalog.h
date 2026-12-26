#pragma once

#include "Payload/PayloadDeviceTypes.h"

namespace AirSimPayload
{
    inline constexpr FDeviceDefinition Devices[] = {
        { TEXT("default"), 1.0f, TEXT("测试载荷"), TEXT("test"), TEXT("default"), TEXT("/Game/Payload/Common/default.default") },
        // 新增模型暂沿用默认测试质量，待有实测数据后再调整。
        { TEXT("Flashlight_Mesh"), 1.0f, TEXT("手电筒"), TEXT("light"), TEXT("flashlight"), TEXT("/Game/Payload/Lighting/Flashlight/Flashlight_Mesh.Flashlight_Mesh") },
        { TEXT("Ak47_Mesh"), 1.0f, TEXT("AK-47 模型"), TEXT("gun"), TEXT("ak47"), TEXT("/Game/Payload/Gun/Ak47/Ak47_Mesh.Ak47_Mesh") },
        { TEXT("Boy_Mesh"), 1.0f, TEXT("小男孩模型"), TEXT("bomb"), TEXT("boy"), TEXT("/Game/Payload/Bomb/Boy/Boy_Mesh.Boy_Mesh") },
        { TEXT("Fatman_Mesh"), 1.0f, TEXT("胖子模型"), TEXT("bomb"), TEXT("fatman"), TEXT("/Game/Payload/Bomb/Fatman/Fatman_Mesh.Fatman_Mesh") },
        { TEXT("Hydrogen_Mesh"), 1.0f, TEXT("氢弹模型"), TEXT("bomb"), TEXT("hydrogen"), TEXT("/Game/Payload/Bomb/Hydrogen/Hydrogen_Mesh.Hydrogen_Mesh") },
    };

    inline const FDeviceDefinition* FindByMeshName(const FString& Name)
    {
        for (const auto& Device : Devices)
        {
            if (Name == Device.mesh_name)
                return &Device;
        }
        return nullptr;
    }

    // 挂架关闭独立物理模拟，直接读取组件质量在换装当帧可能得到 0。
    inline float DeviceMassKg(const FDeviceDefinition* Device)
    {
        return Device ? Device->mass_kg : 1.0f;
    }
}
