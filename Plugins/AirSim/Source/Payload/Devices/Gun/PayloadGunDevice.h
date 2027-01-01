#pragma once

#include "Payload/Core/PayloadDeviceBase.h"
#include "TimerManager.h"
#include "Payload/Devices/Gun/PayloadGunVisualRecoil.h"
#include "Payload/Devices/Gun/PayloadGunBallistics.h"
#include "PayloadGunDevice.generated.h"

enum class EPayloadFireMode : uint8 { Single, Burst, Hold };

struct FPayloadGunProfile
{
    FGunVisualRecoilProfile VisualRecoil;
    FGunBallisticProfile Ballistics;
    int32 MagazineSize = 30;      // 弹容，型号差异点之一。
    float SecondsPerRound = 0.1f; // 连射间隔（秒）。
    int32 BurstRounds = 3;        // burst 模式单次点射的弹数。
};

// 枪械类别公共行为：开火/停射/换弹动作 + 弹药遥测与发射模式属性。所有型号
// 枪械自动继承，挂载生命周期沿用公共外设实现。单发同步完成；burst/hold 由
// 定时循环按射速逐发完成，分离或换弹/切模式时静默停射。
UCLASS(Abstract, Transient)
class AIRSIM_API UPayloadGunDevice : public UPayloadDeviceBase
{
    GENERATED_BODY()

    // 自动化测试不依赖真实计时，直接推步 StepFiring 验证连射循环。
    friend class FPayloadGunTest;

protected:
    virtual void OnMounted() override;
    virtual void OnDetached() override;
    virtual void OnUnmounted() override;
    virtual void OnPropertiesChanged(const FPayloadValues& Changes) override;

    // 型号差异化入口：弹容、射速、点射弹数在子类覆盖 GunProfile，开火特效与
    // 后坐力在 OnFired 中注入。RoundsLeft 为开火后剩余弹药。
    virtual FPayloadGunProfile GunProfile() const { return {}; }
    virtual void OnFired(int32 RoundsLeft) {}
    virtual void OnReloaded() {}

    FPayloadGunProfile Model{};

private:
    TWeakObjectPtr<UPayloadGunVisualRecoil> Recoil;
    // 后坐力是注册组件，被 Owner 强引用即可存活；弹道管理器是普通 UObject，
    // 必须经 UPROPERTY 强引用挂到设备引用链上，否则 GC 一跑即被回收，
    // FireRound 静默失效（弹壳不再弹出而枪照常射击）。
    UPROPERTY(Transient)
    TObjectPtr<UPayloadGunBallistics> Ballistics = nullptr;
    void StopPresentation();
    FPayloadResult HandleFire();
    FPayloadResult HandleReload();

    // 动作处理器共用：返回当前弹药，未挂载或未注册时视为 0。
    int32 CurrentAmmo() const;
    void FireOneRound();
    void StartFiring();
    // 连射循环单步：真实运行由 TimerManager 按射速驱动，测试直接推步。
    void StepFiring();
    void StopFiring();

    EPayloadFireMode FireMode = EPayloadFireMode::Single;
    bool bFiring = false;
    int32 RoundsLeftInBurst = 0;
    FTimerHandle FiringTimer;
};
