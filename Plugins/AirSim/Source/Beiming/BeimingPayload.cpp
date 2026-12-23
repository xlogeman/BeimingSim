// BEIMING patch: 外设挂载/卸下/抛投共享核心实现（见 BeimingPayload.h 说明）。

#include "Beiming/BeimingPayload.h"

#include "PayloadSlots.h" // BEIMING patch: 外设挂载槽位名单 (与 payload RPC 共用真源)

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Engine/StaticMeshActor.h"
#include <sstream>

namespace
{
    // 槽位"最近一次挂载态"相对变换缓存: 卸下/抛投清槽前记录挂接中的相对变换,
    // 装入路径 (拿不到机型蓝图源实例) 据此复位; 游戏侧服务可直接传
    // 蓝图源实例的变换, 传 Identity 则回退本缓存。仅游戏线程读写。
    // 键用弱指针, 热切换重建 Pawn 后自动失效清理。
    TMap<TWeakObjectPtr<const UStaticMeshComponent>, FTransform> GLastMountedTransforms;

    // 槽位默认网格体缓存: 卸下/抛投清槽前登记 (每槽位只记首次观察到的),
    // 装入传 nullptr 网格体时回退 (恢复出厂挂载)。键用弱指针随 Pawn 重建失效。
    TMap<TWeakObjectPtr<const UStaticMeshComponent>, TObjectPtr<UStaticMesh>> GDefaultMeshes;

    void RememberMountedTransform(const UStaticMeshComponent* Slot)
    {
        for (auto It = GLastMountedTransforms.CreateIterator(); It; ++It)
        {
            if (It.Key().IsStale())
            {
                It.RemoveCurrent();
            }
        }
        GLastMountedTransforms.Add(Slot, Slot->GetRelativeTransform());
    }

    void RememberDefaultMesh(const UStaticMeshComponent* Slot)
    {
        for (auto It = GDefaultMeshes.CreateIterator(); It; ++It)
        {
            if (It.Key().IsStale())
            {
                It.RemoveCurrent();
            }
        }
        if (!GDefaultMeshes.Contains(Slot))
        {
            GDefaultMeshes.Add(Slot, Slot->GetStaticMesh());
        }
    }

    // 取缓存的挂载态变换; 无缓存时回退 Slot 当前相对变换 (未卸下过的槽位即蓝图默认)
    FTransform GetMountedTransform(const UStaticMeshComponent* Slot)
    {
        if (const FTransform* Cached = GLastMountedTransforms.Find(Slot))
        {
            return *Cached;
        }
        return Slot->GetRelativeTransform();
    }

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

    // 按挂载网格体名查 PayloadSlots.h 映射表得质量 (kg, 未登记默认 1)
    float ResolveMeshMass(const UStaticMesh* Mesh)
    {
        if (!Mesh)
        {
            return 1.0f;
        }
        const FString MeshName = Mesh->GetName();
        for (int32 i = 0; i < AirSimPayload::kMeshMassCount; ++i)
        {
            if (MeshName == AirSimPayload::kMeshMasses[i].mesh_name)
            {
                return AirSimPayload::kMeshMasses[i].mass_kg;
            }
        }
        return 1.0f;
    }

    // 清空槽位（卸下/抛投共用）：外设从飞机上消失。清槽前先记挂载态变换与默认网格体。
    // 槽位组件本身保持挂接在机体上，仅清网格体/材质/可见性并清除质量覆盖。
    void ClearSlot(UStaticMeshComponent* Slot)
    {
        RememberMountedTransform(Slot);
        RememberDefaultMesh(Slot);
        Slot->SetStaticMesh(nullptr);
        Slot->OverrideMaterials.Reset();
        Slot->SetVisibility(false, true);
        Slot->SetMassOverrideInKg(NAME_None, 1.0f, false); // 清除质量覆盖
        Slot->MarkRenderStateDirty();
    }
}

bool FBeimingPayload::HasDefaultMesh(const APawn* Pawn, const FName& SlotName)
{
    const UStaticMeshComponent* Slot = FindSlotByName(Pawn, SlotName);
    if (!Slot)
    {
        return false;
    }
    // 未清过槽的槽位其当前网格体即默认（蓝图挂载态）
    if (Slot->GetStaticMesh())
    {
        return true;
    }
    if (const TObjectPtr<UStaticMesh>* Default = GDefaultMeshes.Find(Slot))
    {
        return *Default != nullptr;
    }
    return false;
}

bool FBeimingPayload::DismountSlot(const APawn* Pawn, const FName& SlotName, const FString& SocketName,
                                   FString& Error)
{
    UStaticMeshComponent* Slot = FindSlotByName(Pawn, SlotName);
    if (!Slot || !Slot->GetStaticMesh())
    {
        Error = FString::Printf(TEXT("Payload slot '%s' has nothing mounted"), *SocketName);
        return false;
    }
    ClearSlot(Slot);
    return true;
}

bool FBeimingPayload::JettisonSlot(const APawn* Pawn, const FName& SlotName, const FString& SocketName,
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
        Error = FString::Printf(TEXT("Payload slot '%s' jettison failed: no world"), *SocketName);
        return false;
    }

    // 生成独立落体实体（永久保留）：出生点在槽位世界位置沿机体速度稍作前移,
    // 避免与机体碰撞体重叠触发去穿透调整把实体推飞。
    // 顺序关键：先把组件改为 Movable, 再装网格体 (BodyInstance 按动态体创建),
    // 最后开碰撞与物理——若按"静态体创建后再开物理"的顺序, BodyInstance 可能
    // 仍是静态体, 表现为落体悬停原地 (叠在机身里不可见, 像"凭空消失")。
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Params.ObjectFlags |= RF_Transient;
    // 落体继承槽位完整世界变换（含缩放——BP 槽位里配置的外设尺寸），
    // 仅位置沿机体速度前移 0.1s 避免与机体碰撞体重叠
    FTransform SpawnXform = Slot->GetComponentTransform();
    SpawnXform.SetTranslation(SpawnXform.GetTranslation() + UeVelocity * 0.1f);
    AStaticMeshActor* Fallen = World->SpawnActor<AStaticMeshActor>(
        AStaticMeshActor::StaticClass(), SpawnXform, Params);
    if (!Fallen)
    {
        Error = FString::Printf(TEXT("Payload slot '%s' jettison failed: spawn dropped actor failed"), *SocketName);
        return false;
    }
    UStaticMeshComponent* FallenComp = Fallen->GetStaticMeshComponent();
    if (!FallenComp)
    {
        Error = FString::Printf(TEXT("Payload slot '%s' jettison failed: dropped actor has no mesh component"),
                                *SocketName);
        Fallen->Destroy();
        return false;
    }
    FallenComp->SetMobility(EComponentMobility::Movable);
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
    FallenComp->SetCollisionProfileName(TEXT("BlockAll"));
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
    ClearSlot(Slot);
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

    // 槽位恒挂接（卸下/抛投只清网格体不解除挂接）。防御性修复: 万一处于脱离态
    // （旧版本残留/蓝图异常）先挂回机体根组件并关物理。
    if (Slot->GetAttachParent() == nullptr)
    {
        Slot->SetSimulatePhysics(false);
        Slot->AttachToComponent(Pawn->GetRootComponent(), FAttachmentTransformRules::KeepRelativeTransform);
    }
    // 复位相对变换: 调用方传 Identity 时回退"卸下/抛投前挂载态"缓存;
    // 游戏侧服务可直接传蓝图源实例槽位的变换（BP 里怎么设就什么样）。
    const FTransform EffectiveTransform = RelativeTransform.Equals(FTransform::Identity)
                                              ? GetMountedTransform(Slot)
                                              : RelativeTransform;
    Slot->SetRelativeTransform(EffectiveTransform);
    // 装入网格体优先级: 显式 NewMesh > 默认网格体缓存（恢复出厂挂载）> 槽位现有网格体。
    // 装入永远是重新生成语义: 绝不回收卸下/抛出的旧实体。
    UStaticMesh* EffectiveMesh = NewMesh;
    if (!EffectiveMesh)
    {
        if (const TObjectPtr<UStaticMesh>* Default = GDefaultMeshes.Find(Slot))
        {
            EffectiveMesh = *Default;
        }
        else
        {
            EffectiveMesh = Slot->GetStaticMesh().Get();
        }
    }
    Slot->SetStaticMesh(EffectiveMesh);
    Slot->OverrideMaterials.Reset();
    Slot->SetVisibility(EffectiveMesh != nullptr, true);
    if (EffectiveMesh)
    {
        // 挂载即恢复该外设的登记质量（与抛投用同一张真源表）
        Slot->SetMassOverrideInKg(NAME_None, ResolveMeshMass(EffectiveMesh), true);
        RememberMountedTransform(Slot);
    }
    Slot->MarkRenderStateDirty();
    return true;
}

void FBeimingPayload::BuildSlotStatusJson(const APawn* Pawn, const FString& VehicleName, std::string& OutJson)
{
    std::ostringstream json;
    json << "{\"vehicle\":\"" << TCHAR_TO_UTF8(*VehicleName) << "\",\"slots\":[";
    bool first_slot = true;
    for (int32 i = 0; i < AirSimPayload::kSlotCount; ++i)
    {
        const FName slot_name = FName(AirSimPayload::kSlotNames[i]);
        const UStaticMeshComponent* slot = FindSlotByName(Pawn, slot_name);

        const UStaticMesh* mesh = slot ? slot->GetStaticMesh() : nullptr;
        // 槽位组件恒挂接: mounted 即"有网格体"; 卸下/抛投后网格体清空 → 空挂。
        const bool mounted = mesh != nullptr;
        // GetMass 在物理关闭时返回 BodyInstance 的配置/推算质量
        const float mass = mounted && slot ? slot->GetMass() : 0.0f;

        if (!first_slot)
        {
            json << ",";
        }
        first_slot = false;
        json << "{\"name\":\"" << TCHAR_TO_UTF8(*slot_name.ToString()) << "\","
             << "\"mounted\":" << (mounted ? "true" : "false") << ","
             << "\"asset\":\"" << (mesh ? TCHAR_TO_UTF8(*mesh->GetName()) : "") << "\","
             << "\"mass\":" << mass << ","
             << "\"dropped\":false}"; // 字段保留兼容旧客户端, 抛投后槽位即空挂
    }
    json << "]}";
    OutJson = json.str();
}
