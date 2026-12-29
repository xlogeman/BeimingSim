#include "Payload/Core/PayloadDeviceBase.h"
#include "Payload/Runtime/PayloadRuntimeState.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Pawn.h"

namespace
{
    using ECode = EPayloadErrorCode;

    // 值类型必须与注册时的默认值声明一致；字符串/布尔不参与上下界比较，
    // 声明了 min/max 即注册错误。
    ECode CheckValue(const FPayloadPropertyDefinition& Def, const FPayloadValue& Value)
    {
        if (Value.GetIndex() != Def.DefaultValue.GetIndex())
            return ECode::InvalidParameter;
        if (!Value.IsType<double>() && !Value.IsType<int32>())
            return (Def.Min || Def.Max) ? ECode::InvalidParameter : ECode::Ok;
        const double Number = Value.IsType<double>() ? Value.Get<double>() : Value.Get<int32>();
        if (!FMath::IsFinite(Number) || (Def.Min && !FMath::IsFinite(*Def.Min)) ||
            (Def.Max && !FMath::IsFinite(*Def.Max)))
            return ECode::InvalidParameter;
        return (Def.Min && Number < *Def.Min) || (Def.Max && Number > *Def.Max)
            ? ECode::OutOfRange : ECode::Ok;
    }
}

UPayloadRuntimeState* UPayloadDeviceBase::LiveRuntime() const
{
    check(IsInGameThread());
    // 即时校验 Outer 归属，宿主释放或设备被替换后自动失效。
    auto* Runtime = Cast<UPayloadRuntimeState>(GetOuter());
    return IsValid(Runtime) && Runtime->GetDevice() == this ? Runtime : nullptr;
}

UPayloadRuntimeState* UPayloadDeviceBase::MountedRuntime() const
{
    auto* Runtime = LiveRuntime();
    return Runtime && !Runtime->IsDetached() ? Runtime : nullptr;
}

UStaticMeshComponent* UPayloadDeviceBase::GetHostComponent() const
{
    auto* Runtime = LiveRuntime();
    return Runtime ? Cast<UStaticMeshComponent>(Runtime->GetOuter()) : nullptr;
}

bool UPayloadDeviceBase::IsDetached() const
{
    const auto* Runtime = LiveRuntime();
    return Runtime && Runtime->IsDetached();
}

bool UPayloadDeviceBase::IsMounted() const
{
    return MountedRuntime() != nullptr;
}

UStaticMeshComponent* UPayloadDeviceBase::GetSlotComponent() const
{
    auto* Runtime = MountedRuntime();
    return Runtime ? Cast<UStaticMeshComponent>(Runtime->GetOuter()) : nullptr;
}

APawn* UPayloadDeviceBase::GetVehiclePawn() const
{
    auto* Slot = GetSlotComponent();
    auto* Pawn = Slot ? Cast<APawn>(Slot->GetOwner()) : nullptr;
    return IsValid(Pawn) && !Pawn->IsActorBeingDestroyed() ? Pawn : nullptr;
}

FGuid UPayloadDeviceBase::GetInstanceId() const
{
    const auto* Runtime = MountedRuntime();
    return Runtime ? Runtime->GetInstanceId() : FGuid();
}

bool UPayloadDeviceBase::SetWorkState(EPayloadWorkState State)
{
    auto* Runtime = LiveRuntime();
    if (!Runtime)
        return false;
    Runtime->SetState(State);
    return true;
}

bool UPayloadDeviceBase::RegisterProperty(const FString& Name, const FPayloadPropertyDefinition& Def)
{
    if (!IsMounted() || Name.IsEmpty() || Capabilities.Properties.Contains(Name) ||
        CheckValue(Def, Def.DefaultValue) != ECode::Ok)
        return false;
    Capabilities.Properties.Add(Name, Def);
    Current.Add(Name, Def.DefaultValue);
    return true;
}

bool UPayloadDeviceBase::RegisterAction(const FString& Name, const FPayloadActionDefinition& Def, FAction Handler)
{
    if (!IsMounted() || Name.IsEmpty() || !Handler || Handlers.Contains(Name))
        return false;
    for (const auto& Param : Def.Parameters)
        if (Param.Key.IsEmpty() || CheckValue(Param.Value, Param.Value.DefaultValue) != ECode::Ok)
            return false;
    Capabilities.Actions.Add(Name, Def);
    Handlers.Add(Name, MoveTemp(Handler));
    return true;
}

FPayloadResult UPayloadDeviceBase::GetCapabilities(FPayloadCapabilities& Out) const
{
    Out = {};
    if (!IsMounted())
        return { ECode::StaleInstance, {} };
    Out = Capabilities;
    return {};
}

FPayloadResult UPayloadDeviceBase::GetProperties(FPayloadValues& Out) const
{
    Out.Reset();
    if (!IsMounted())
        return { ECode::StaleInstance, {} };
    Out = Current;
    return {};
}

FPayloadResult UPayloadDeviceBase::Publish(const FString& Name, const FPayloadValue& Value)
{
    if (!LiveRuntime())
        return { ECode::StaleInstance, Name };
    const auto* Def = Capabilities.Properties.Find(Name);
    if (!Def)
        return { ECode::UnsupportedProperty, Name };
    const auto Code = CheckValue(*Def, Value);
    if (Code == ECode::Ok)
        Current.FindChecked(Name) = Value;
    return { Code, Name };
}

FPayloadResult UPayloadDeviceBase::SetProperties(const FPayloadValues& Changes)
{
    if (!IsMounted())
        return { ECode::StaleInstance, {} };
    for (const auto& Item : Changes)
    {
        const auto* Def = Capabilities.Properties.Find(Item.Key);
        if (!Def)
            return { ECode::UnsupportedProperty, Item.Key };
        if (!Def->bWritable)
            return { ECode::ReadOnlyProperty, Item.Key };
        const auto Code = CheckValue(*Def, Item.Value);
        if (Code != ECode::Ok)
            return { Code, Item.Key };
    }
    if (!Changes.IsEmpty())
    {
        // 设备级校验基于合并后的完整候选状态，整批通过才写入。
        if (ValidateProperties)
        {
            FPayloadValues Proposed = Current;
            Proposed.Append(Changes);
            const auto Result = ValidateProperties(Proposed);
            if (!Result.IsOk())
                return Result;
        }
        Current.Append(Changes);
        OnPropertiesChanged(Changes);
    }
    return {};
}

FPayloadResult UPayloadDeviceBase::ExecuteAction(const FString& Name, const FPayloadValues& Params)
{
    if (!IsMounted())
        return { ECode::StaleInstance, Name };
    const auto* Handler = Handlers.Find(Name);
    if (!Handler)
        return { ECode::UnsupportedAction, Name };
    const auto& Spec = Capabilities.Actions.FindChecked(Name).Parameters;
    if (Params.Num() != Spec.Num())
        return { ECode::InvalidParameter, Name };
    for (const auto& Item : Params)
    {
        const auto* Def = Spec.Find(Item.Key);
        if (!Def)
            return { ECode::InvalidParameter, Item.Key };
        const auto Code = CheckValue(*Def, Item.Value);
        if (Code != ECode::Ok)
            return { Code, Item.Key };
    }
    return (*Handler)(Params);
}
