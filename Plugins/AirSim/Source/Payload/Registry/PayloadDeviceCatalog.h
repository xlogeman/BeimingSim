#pragma once

#include "Payload/Registry/PayloadDeviceDefinition.h"

namespace AirSimPayload
{
    AIRSIM_API TConstArrayView<FDeviceDefinition> GetDevices();
    AIRSIM_API const FDeviceDefinition* FindByMeshName(const FString& Name);
    AIRSIM_API float DeviceMassKg(const FDeviceDefinition* Device);
    UPayloadDeviceBase* CreateDevice(UObject* Outer, const FString& MeshName);
}
