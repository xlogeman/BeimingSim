#pragma once

#include "Payload/Core/PayloadDeviceBase.h"
#include "PayloadGunDevice.generated.h"

struct FPayloadGunProfile
{
    int32 MagazineSize = 30; // 弹容，型号差异点之一。
};

// 枪械类别公共行为：开火/换弹动作 + 弹药只读遥测。所有型号枪械自动继承，
// 挂载生命周期沿用公共外设实现。弹药与动作全部同步完成，无后台状态。
UCLASS(Abstract, Transient)
class AIRSIM_API UPayloadGunDevice : public UPayloadDeviceBase
{
    GENERATED_BODY()

protected:
    virtual void OnMounted() override;

    // 型号差异化入口：弹容、射速等在子类覆盖 GunProfile，开火特效与
    // 后坐力在 OnFired 中注入。RoundsLeft 为开火后剩余弹药。
    virtual FPayloadGunProfile GunProfile() const { return {}; }
    virtual void OnFired(int32 RoundsLeft) {}
    virtual void OnReloaded() {}

    FPayloadGunProfile Model{};

private:
    // 动作处理器共用：返回当前弹药，未挂载或未注册时视为 0。
    int32 CurrentAmmo() const;
};
