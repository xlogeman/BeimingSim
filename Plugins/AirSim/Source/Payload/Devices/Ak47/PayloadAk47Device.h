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
        Profile.VisualRecoil = { 1.5f, 3.f, 0.6f, 0.30f };
        Profile.VisualRecoil.MaxLiftDegrees = 7.f;
        Profile.VisualRecoil.LiftBlend = 0.22f;

        // 弹道视觉：弹芯沿 SocketCore 的 X 轴直射，弹壳从 SocketCase 抛出。
        // 资产在 /Game/Payload/Gun/Ak47/ 下，数值为视觉参数，进 sim 实测再调。
        Profile.Ballistics.CasingMesh = TSoftObjectPtr<UStaticMesh>(
            FSoftObjectPath(TEXT("/Game/Payload/Gun/Ak47/Ak47-Case_Mesh.Ak47-Case_Mesh")));
        Profile.Ballistics.BulletMesh = TSoftObjectPtr<UStaticMesh>(
            FSoftObjectPath(TEXT("/Game/Payload/Gun/Ak47/Ak47-Core_Mesh.Ak47-Core_Mesh")));
        Profile.Ballistics.MuzzleSpeed = 7500.f; // 视觉弹速 75m/s（真实弹速 715m/s 视觉上不可追）
        Profile.Ballistics.EjectRight = 35.f;
        Profile.Ballistics.EjectUp = 100.f;
        Profile.Ballistics.Lifetime = 20.f;
        Profile.Ballistics.Spin = FVector(600.f, 0.f, 0.f);
        return Profile;
    }
};
