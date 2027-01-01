#pragma once

#include "Payload/Devices/Gun/PayloadGunDevice.h"
#include "PayloadAk47Device.generated.h"

// 型号仅声明参数，动作与遥测继承枪械类别实现。
UCLASS(Transient)
class AIRSIM_API UPayloadAk47Device : public UPayloadGunDevice
{
    GENERATED_BODY()

protected:
    virtual FPayloadGunProfile GunProfile() const override
    {
        FPayloadGunProfile Profile;
        Profile.MagazineSize = 30;
        Profile.SecondsPerRound = 0.1f;
        Profile.BurstRounds = 3;
        return Profile;
    }
};
