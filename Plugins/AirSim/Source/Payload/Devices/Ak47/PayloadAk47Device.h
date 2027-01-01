#pragma once

#include "Payload/Devices/Gun/PayloadGunDevice.h"
#include "PayloadAk47Device.generated.h"

// AK-47 型号：弹容 30 发即类别默认值，开火/换弹/弹药遥测全部继承枪械
// 公共行为。后续型号差异（弹容、射速、特效）通过覆盖 GunProfile/OnFired 注入。
UCLASS(Transient)
class AIRSIM_API UPayloadAk47Device : public UPayloadGunDevice
{
    GENERATED_BODY()
};
