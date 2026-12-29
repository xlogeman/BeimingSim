// BEIMING patch: 外设挂载/卸下/分离共享核心实现（见 BeimingPayload.h 说明）。

#include "Beiming/BeimingPayload.h"

#include "Payload/PayloadRuntimeState.h"
#include "Payload/PayloadSlots.h"
#include "Payload/PayloadDeviceCatalog.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Engine/StaticMeshActor.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonWriter.h"

// BEIMING patch: 挂载状态变更广播（定义见 BeimingPayload.h）
FOnBeimingPayloadChanged FBeimingPayload::OnPayloadChanged;

namespace
{
    // 按组件名在 Pawn 上查找挂载槽位（与 WorldSimApi/DroneAppearanceApplier 同一匹配规则）
    UStaticMeshComponent* FindSlotByName(const APawn* Pawn, const FName& SlotName)
    {
        if (!Pawn)
        {
            return nullptr;
        }
        TArray<UStaticMeshComponent*> Comps;
        Pawn->GetComponents<UStaticMeshComponent>(Comps);
        for (UStaticMeshComponent* Comp : Comps)
        {
            if (Comp->GetFName() == SlotName)
            {
                return Comp;
            }
        }
        return nullptr;
    }

    const AirSimPayload::FDeviceDefinition* FindPayloadInfo(const UStaticMesh* Mesh)
    {
        return Mesh ? AirSimPayload::FindByMeshName(Mesh->GetName()) : nullptr;
    }

    float ResolveMeshMass(const UStaticMesh* Mesh)
    {
        return AirSimPayload::DeviceMassKg(FindPayloadInfo(Mesh));
    }

    // 清空槽位（卸下/分离共用）：外设从飞机上消失。
    // 槽位组件本身保持挂接在机体上，仅清网格体/材质/可见性并清除质量覆盖；
    // 相对变换不动（始终是当前机型蓝图同步的挂载位）。
    void ClearSlot(UStaticMeshComponent* Slot, bool bDetached)
    {
        UPayloadRuntimeState::Release(Slot, bDetached);
        Slot->SetStaticMesh(nullptr);
        Slot->OverrideMaterials.Reset();
        Slot->SetVisibility(false, true);
        Slot->SetMassOverrideInKg(NAME_None, 1.0f, false); // 清除质量覆盖
        Slot->MarkRenderStateDirty();
    }
}

bool FBeimingPayload::UnmountSlot(const APawn* Pawn, const FName& SlotName, const FString& SocketName,
                                   FString& Error)
{
    UStaticMeshComponent* Slot = FindSlotByName(Pawn, SlotName);
    if (!Slot || !Slot->GetStaticMesh())
    {
        Error = FString::Printf(TEXT("Payload slot '%s' has nothing mounted"), *SocketName);
        return false;
    }
    ClearSlot(Slot, false);
    OnPayloadChanged.Broadcast(); // BEIMING patch: 通知 UI 等订阅方槽位已变化
    return true;
}

bool FBeimingPayload::DetachSlot(const APawn* Pawn, const FName& SlotName, const FString& SocketName,
                                   const FVector& UeVelocity, FString& Error)
{
    UStaticMeshComponent* Slot = FindSlotByName(Pawn, SlotName);
    if (!Slot || !Slot->GetStaticMesh())
    {
        Error = FString::Printf(TEXT("Payload slot '%s' has nothing mounted"), *SocketName);
        return false;
    }
    UWorld* World = Pawn ? Pawn->GetWorld() : nullptr;
    if (!World)
    {
        Error = FString::Printf(TEXT("Payload slot '%s' detach failed: no world"), *SocketName);
        return false;
    }

    // 从挂架原位释放，靠碰撞过滤避免机体去穿透冲量。
    // 顺序关键：先把组件改为 Movable, 再装网格体 (BodyInstance 按动态体创建),
    // 最后开碰撞与物理——若按"静态体创建后再开物理"的顺序, BodyInstance 可能
    // 仍是静态体, 表现为落体悬停原地 (叠在机身里不可见, 像"凭空消失")。
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Params.ObjectFlags |= RF_Transient;
    const FTransform SpawnXform = Slot->GetComponentTransform();
    AStaticMeshActor* Fallen = World->SpawnActor<AStaticMeshActor>(
        AStaticMeshActor::StaticClass(), SpawnXform, Params);
    if (!Fallen)
    {
        Error = FString::Printf(TEXT("Payload slot '%s' detach failed: spawn dropped actor failed"), *SocketName);
        return false;
    }
    UStaticMeshComponent* FallenComp = Fallen->GetStaticMeshComponent();
    if (!FallenComp)
    {
        Error = FString::Printf(TEXT("Payload slot '%s' detach failed: dropped actor has no mesh component"),
                                *SocketName);
        Fallen->Destroy();
        return false;
    }
    // 与 DefaultEngine.ini 的 DetachedPayload 对应。包含子 Actor 的碰撞组件。
    constexpr ECollisionChannel PayloadChannel = ECC_GameTraceChannel1;
    TInlineComponentArray<UPrimitiveComponent*> AircraftParts;
    Pawn->GetComponents<UPrimitiveComponent>(AircraftParts, true);
    for (UPrimitiveComponent* Part : AircraftParts)
    {
        Part->SetCollisionResponseToChannel(PayloadChannel, ECR_Ignore);
    }
    FallenComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    FallenComp->SetMobility(EComponentMobility::Movable);
    FallenComp->SetCollisionObjectType(PayloadChannel);
    FallenComp->SetCollisionResponseToAllChannels(ECR_Block);
    FallenComp->SetStaticMesh(Slot->GetStaticMesh());
    // 逐材质槽复制槽位当前生效的材质（覆盖 OverrideMaterials 情形，
    // 也兜底 BP 里直接配在组件材质槽的默认材质）
    const int32 NumMaterials = Slot->GetNumMaterials();
    for (int32 MatIdx = 0; MatIdx < NumMaterials; ++MatIdx)
    {
        FallenComp->SetMaterial(MatIdx, Slot->GetMaterial(MatIdx));
    }
    FallenComp->SetHiddenInGame(false, true);
    FallenComp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    FallenComp->SetEnableGravity(true);
    FallenComp->SetLinearDamping(0.0f);
    FallenComp->SetMassOverrideInKg(NAME_None, ResolveMeshMass(FallenComp->GetStaticMesh()), true);
    FallenComp->SetSimulatePhysics(true);
    FallenComp->SetPhysicsLinearVelocity(UeVelocity, false);
    FallenComp->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector, false);
    FallenComp->MarkRenderStateDirty();

    UE_LOG(LogTemp, Log,
           TEXT("BeimingPayload: jettison '%s' mesh='%s' at %s vel=%s simulating=%d"),
           *SocketName, *FallenComp->GetStaticMesh()->GetName(), *SpawnXform.GetTranslation().ToCompactString(),
           *UeVelocity.ToCompactString(), FallenComp->IsSimulatingPhysics() ? 1 : 0);

    // 落体已独立存在, 槽位清空（同卸下: 外设不再属于飞机）
    ClearSlot(Slot, true);
    OnPayloadChanged.Broadcast(); // BEIMING patch: 通知 UI 等订阅方槽位已变化
    return true;
}

bool FBeimingPayload::MountOneSlot(APawn* Pawn, const FName& SlotName, const FString& SocketName,
                                   UStaticMesh* NewMesh, const FTransform& RelativeTransform, FString& Error)
{
    if (!Pawn || !Pawn->GetRootComponent())
    {
        Error = FString::Printf(TEXT("Payload slot '%s' mount failed: pawn or root missing"), *SocketName);
        return false;
    }
    UStaticMeshComponent* Slot = FindSlotByName(Pawn, SlotName);
    if (!Slot)
    {
        Error = FString::Printf(TEXT("Unknown payload slot '%s'"), *SocketName);
        return false;
    }

    // 槽位恒挂接（卸下/分离只清网格体不解除挂接）。防御性修复: 万一处于脱离态
    // （旧版本残留/蓝图异常）先挂回机体根组件并关物理。
    if (Slot->GetAttachParent() == nullptr)
    {
        Slot->SetSimulatePhysics(false);
        Slot->AttachToComponent(Pawn->GetRootComponent(), FAttachmentTransformRules::KeepRelativeTransform);
    }
    // 相对变换: 调用方传蓝图源实例槽位变换时按传入值复位（RPC 挂载路径）;
    // 传 Identity 则沿用组件当前相对变换——槽位恒挂接且由 DroneAppearanceApplier
    // 按当前机型蓝图同步, 该值就是当前机型的挂载位（不缓存, 缓存会跨机型串位）。
    if (!RelativeTransform.Equals(FTransform::Identity))
    {
        Slot->SetRelativeTransform(RelativeTransform);
    }
    // 装入永远是重新生成语义: 绝不回收卸下/抛出的旧实体。
    // NewMesh 为 nullptr 时保留槽位当前网格体（防御性容错, 调用方正常都传显式网格体）。
    UStaticMesh* EffectiveMesh = NewMesh ? NewMesh : Slot->GetStaticMesh().Get();
    if (NewMesh)
        UPayloadRuntimeState::Release(Slot);
    Slot->SetStaticMesh(EffectiveMesh);
    Slot->OverrideMaterials.Reset();
    Slot->SetVisibility(EffectiveMesh != nullptr, true);
    Slot->SetHiddenInGame(false, true); // 防御: 与分离路径一致, 排除运行期被隐藏
    if (EffectiveMesh)
    {
        // 挂载即恢复该外设的登记质量（与分离用同一张真源表）
        Slot->SetMassOverrideInKg(NAME_None, ResolveMeshMass(EffectiveMesh), true);
    }
    Slot->MarkRenderStateDirty();
    UPayloadRuntimeState::Resolve(Slot);
    OnPayloadChanged.Broadcast(); // BEIMING patch: 通知 UI 等订阅方槽位已变化
    return true;
}

void FBeimingPayload::BuildSlotStatusJson(const APawn* Pawn, const FString& VehicleName, std::string& OutJson)
{
    FString Result;
    auto Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Result);
    Writer->WriteObjectStart();
    Writer->WriteValue(TEXT("vehicle"), VehicleName);
    Writer->WriteArrayStart(TEXT("slots"));
    for (int32 i = 0; i < AirSimPayload::kSlotCount; ++i)
    {
        const FName slot_name = FName(AirSimPayload::kSlotNames[i]);
        UStaticMeshComponent* slot = FindSlotByName(Pawn, slot_name);

        const UStaticMesh* mesh = slot ? slot->GetStaticMesh() : nullptr;
        // 槽位组件恒挂接: mounted 即"有网格体"; 卸下/分离后网格体清空 → 空挂。
        const bool mounted = mesh != nullptr;
        const auto* Info = FindPayloadInfo(mesh);
        const float mass = mounted ? AirSimPayload::DeviceMassKg(Info) : 0.0f;
        Writer->WriteObjectStart();
        Writer->WriteValue(TEXT("name"), FString(AirSimPayload::kSlotNames[i]));
        Writer->WriteValue(TEXT("mounted"), mounted);
        Writer->WriteValue(TEXT("asset"), mesh ? mesh->GetName() : FString());
        Writer->WriteValue(TEXT("mass"), mass);
        Writer->WriteValue(TEXT("dropped"), false);
        Writer->WriteValue(TEXT("type"), FString(Info ? Info->type : (mounted ? TEXT("unknown") : TEXT("none"))));
        Writer->WriteValue(TEXT("device_id"), FString(Info ? Info->device_id : TEXT("")));
        Writer->WriteValue(TEXT("display_name"), FString(Info ? Info->display_name : TEXT("")));
        const auto* Runtime = UPayloadRuntimeState::Resolve(slot);
        Writer->WriteValue(TEXT("instance_id"), Runtime ? Runtime->GetInstanceId().ToString(EGuidFormats::Digits) : FString());
        Writer->WriteValue(TEXT("state"), FString(Runtime ? Runtime->StateName() : TEXT("none")));
        Writer->WriteObjectEnd();
    }
    Writer->WriteArrayEnd();
    Writer->WriteObjectEnd();
    Writer->Close();
    OutJson = TCHAR_TO_UTF8(*Result);
}
