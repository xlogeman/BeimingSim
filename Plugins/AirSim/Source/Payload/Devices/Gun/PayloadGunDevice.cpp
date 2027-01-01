#include "Payload/Devices/Gun/PayloadGunDevice.h"

// 枪械公共行为：属性与动作注册在挂载时完成，处理器捕获 this —— 设备对象
// 由 RuntimeState 持有，挂载期间始终有效；分离后 ExecuteAction 在基类入口
// 即返回 StaleInstance，处理器不会执行。
void UPayloadGunDevice::OnMounted()
{
    Model = GunProfile();

    // 弹药为只读遥测：能力声明携带 0..弹容 范围，地面站据此做按钮门控。
    FPayloadPropertyDefinition Ammo;
    Ammo.DefaultValue.Set<int32>(Model.MagazineSize);
    Ammo.Min = 0.0;
    Ammo.Max = static_cast<double>(Model.MagazineSize);
    Ammo.bWritable = false;
    RegisterProperty(TEXT("ammo"), Ammo);

    // 两个动作均无参数，协议层要求空参数也传 {}，由基类入口完成校验。
    FPayloadActionDefinition NoParams;

    RegisterAction(TEXT("fire"), NoParams, [this](const FPayloadValues&) -> FPayloadResult
    {
        if (CurrentAmmo() <= 0)
            return { EPayloadErrorCode::DeviceBusy, TEXT("ammo") };
        const int32 RoundsLeft = CurrentAmmo() - 1;
        // TVariant 无隐式数值构造，遥测值须显式 Set。
        FPayloadValue Published;
        Published.Set<int32>(RoundsLeft);
        Publish(TEXT("ammo"), Published);
        OnFired(RoundsLeft);
        return {};
    });

    RegisterAction(TEXT("reload"), NoParams, [this](const FPayloadValues&) -> FPayloadResult
    {
        // 满弹换弹为无害空操作，直接成功；同步模型，无换弹中状态。
        FPayloadValue Published;
        Published.Set<int32>(Model.MagazineSize);
        Publish(TEXT("ammo"), Published);
        OnReloaded();
        return {};
    });
}

int32 UPayloadGunDevice::CurrentAmmo() const
{
    const auto* Ammo = Values().Find(TEXT("ammo"));
    return Ammo ? Ammo->Get<int32>() : 0;
}
