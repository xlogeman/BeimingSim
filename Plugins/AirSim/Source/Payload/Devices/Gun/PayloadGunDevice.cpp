#include "Payload/Devices/Gun/PayloadGunDevice.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"

namespace
{
    bool TryParseFireMode(const FString& Text, EPayloadFireMode& Out)
    {
        if (Text == TEXT("single"))
            Out = EPayloadFireMode::Single;
        else if (Text == TEXT("burst"))
            Out = EPayloadFireMode::Burst;
        else if (Text == TEXT("hold"))
            Out = EPayloadFireMode::Hold;
        else
            return false;
        return true;
    }
}

// 枪械公共行为：属性与动作注册在挂载时完成，处理器捕获 this —— 设备对象
// 由 RuntimeState 持有，挂载期间始终有效；分离后 ExecuteAction 在基类入口
// 即返回 StaleInstance，处理器不会执行。
void UPayloadGunDevice::OnMounted()
{
    Model = GunProfile();
    Recoil = UPayloadGunVisualRecoil::Create(GetSlotComponent(), Model.VisualRecoil);
    // Profile 未配置弹道资源时返回 nullptr，型号 opt-out，与后坐力同惯例。
    Ballistics = UPayloadGunBallistics::Create(GetSlotComponent(), Model.Ballistics);

    // 弹药为只读遥测：能力声明携带 0..弹容 范围，地面站据此做按钮门控。
    FPayloadPropertyDefinition Ammo;
    Ammo.DefaultValue.Set<int32>(Model.MagazineSize);
    Ammo.Min = 0.0;
    Ammo.Max = static_cast<double>(Model.MagazineSize);
    Ammo.bWritable = false;
    RegisterProperty(TEXT("ammo"), Ammo);

    // 发射模式：可写字符串属性，取值白名单由设备级验证器把关。
    // 命名避开成员 FireMode（EPayloadFireMode），防止遮蔽。
    FPayloadPropertyDefinition FireModeProp;
    FireModeProp.DefaultValue.Set<FString>(TEXT("single"));
    FireModeProp.bWritable = true;
    RegisterProperty(TEXT("fire_mode"), FireModeProp);

    SetPropertyValidator([this](const FPayloadValues& Proposed) -> FPayloadResult
    {
        const auto* Mode = Proposed.Find(TEXT("fire_mode"));
        EPayloadFireMode Parsed;
        if (Mode && !TryParseFireMode(Mode->Get<FString>(), Parsed))
            return { EPayloadErrorCode::InvalidParameter, TEXT("fire_mode") };
        return {};
    });

    // 动作均无参数，协议层要求空参数也传 {}，由基类入口完成校验。
    FPayloadActionDefinition NoParams;

    RegisterAction(TEXT("fire"), NoParams, [this](const FPayloadValues&) -> FPayloadResult
    {
        return HandleFire();
    });

    // 停射幂等：burst 打完后再调、hold 松手事件重复到达均为无害空操作。
    RegisterAction(TEXT("fire_stop"), NoParams, [this](const FPayloadValues&) -> FPayloadResult
    {
        StopFiring();
        return {};
    });

    RegisterAction(TEXT("reload"), NoParams, [this](const FPayloadValues&) -> FPayloadResult
    {
        return HandleReload();
    });
}

FPayloadResult UPayloadGunDevice::HandleFire()
{
    if (bFiring)
        return { EPayloadErrorCode::DeviceBusy, TEXT("fire") };
    if (CurrentAmmo() <= 0)
        return { EPayloadErrorCode::DeviceBusy, TEXT("ammo") };
    if (FireMode == EPayloadFireMode::Single)
    {
        FireOneRound();
        return {};
    }
    StartFiring();
    return {};
}

FPayloadResult UPayloadGunDevice::HandleReload()
{
    StopFiring();  // 换弹前静默停射。
    // 满弹换弹为无害空操作，直接成功；同步模型，无换弹中状态。
    FPayloadValue Published;
    Published.Set<int32>(Model.MagazineSize);
    Publish(TEXT("ammo"), Published);
    OnReloaded();
    return {};
}

void UPayloadGunDevice::OnUnmounted()
{
    StopPresentation();
}

void UPayloadGunDevice::OnDetached()
{
    StopPresentation();
}

void UPayloadGunDevice::StopPresentation()
{
    StopFiring();
    if (auto* Visual = Recoil.Get())
        Visual->Remove();
    Recoil.Reset();
    if (Ballistics)
        Ballistics->Remove();
    Ballistics = nullptr;
}

void UPayloadGunDevice::OnPropertiesChanged(const FPayloadValues& Changes)
{
    const auto* Mode = Changes.Find(TEXT("fire_mode"));
    if (Mode && TryParseFireMode(Mode->Get<FString>(), FireMode))
        StopFiring();  // 切模式前静默停射；幂等，未射击时无副作用。
}

int32 UPayloadGunDevice::CurrentAmmo() const
{
    const auto* Ammo = Values().Find(TEXT("ammo"));
    return Ammo ? Ammo->Get<int32>() : 0;
}

void UPayloadGunDevice::FireOneRound()
{
    const int32 RoundsLeft = CurrentAmmo() - 1;
    // TVariant 无隐式数值构造，遥测值须显式 Set。
    FPayloadValue Published;
    Published.Set<int32>(RoundsLeft);
    Publish(TEXT("ammo"), Published);
    if (auto* Visual = Recoil.Get())
        Visual->Play();
    // 弹壳抛出与弹芯飞行：跟着每发走，single/burst/hold 三模式自动全覆盖。
    if (auto* Visuals = Ballistics.Get())
        Visuals->FireRound();
    OnFired(RoundsLeft);
}

void UPayloadGunDevice::StartFiring()
{
    const auto* Pawn = GetVehiclePawn();
    if (!Pawn)
        return;
    bFiring = true;
    RoundsLeftInBurst = Model.BurstRounds;
    SetWorkState(EPayloadWorkState::Active);
    StepFiring();  // 扳机即首响：第一发立即射出，后续按射速循环。
    if (!bFiring)
        return;      // 首响即打空（弹容 1 或更少），无需起定时。
    // CreateUObject 弱绑定：设备释放后定时自动失效。
    Pawn->GetWorld()->GetTimerManager().SetTimer(FiringTimer,
        FTimerDelegate::CreateUObject(this, &UPayloadGunDevice::StepFiring),
        FMath::Max(Model.SecondsPerRound, 0.01f), true);
}

void UPayloadGunDevice::StepFiring()
{
    if (!bFiring)
        return;
    if (!IsMounted())
    {
        StopFiring();
        return;
    }
    FireOneRound();
    const bool bBurstDone = FireMode == EPayloadFireMode::Burst && --RoundsLeftInBurst <= 0;
    if (bBurstDone || CurrentAmmo() <= 0)
        StopFiring();
}

void UPayloadGunDevice::StopFiring()
{
    if (!bFiring)
        return;
    bFiring = false;
    RoundsLeftInBurst = 0;
    if (const auto* Pawn = GetVehiclePawn())
        Pawn->GetWorld()->GetTimerManager().ClearTimer(FiringTimer);
    SetWorkState(EPayloadWorkState::Idle);
}
