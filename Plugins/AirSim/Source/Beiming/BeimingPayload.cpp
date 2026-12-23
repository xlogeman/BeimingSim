// BEIMING patch: 外设挂载/投放共享核心实现（见 BeimingPayload.h 说明）。

#include "Beiming/BeimingPayload.h"

#include "PayloadSlots.h" // BEIMING patch: 外设挂载槽位名单 (与 payload RPC 共用真源)

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"
#include <sstream>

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

    // 按挂载网格体名查 PayloadSlots.h 映射表得投放/恢复质量 (kg, 未登记默认 1)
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
}

bool FBeimingPayload::DropOneSlot(const APawn* Pawn, const FName& SlotName, const FString& SocketName,
                                  const FVector& UeVelocity, FString& Error)
{
    UStaticMeshComponent* Slot = FindSlotByName(Pawn, SlotName);
    if (!Slot || !Slot->GetStaticMesh())
    {
        Error = FString::Printf(TEXT("Payload slot '%s' has nothing mounted"), *SocketName);
        return false;
    }
    if (Slot->GetAttachParent() == nullptr)
    {
        Error = FString::Printf(TEXT("Payload slot '%s' was already dropped"), *SocketName);
        return false;
    }

    Slot->SetMassOverrideInKg(NAME_None, ResolveMeshMass(Slot->GetStaticMesh()), true);
    Slot->DetachFromComponent(FDetachmentTransformRules(
        EDetachmentRule::KeepWorld, EDetachmentRule::KeepWorld, EDetachmentRule::KeepWorld, true));
    Slot->SetSimulatePhysics(true);
    Slot->SetPhysicsLinearVelocity(UeVelocity, false);
    Slot->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector, false);
    Slot->MarkRenderStateDirty();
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

    // 已投放的槽位先挂回机体根组件（蓝图槽位均挂根组件，见 DroneAppearanceApplier）；
    // 已挂载时跳过，保持现挂接关系（"换装"路径）。
    if (Slot->GetAttachParent() == nullptr)
    {
        Slot->SetSimulatePhysics(false);
        Slot->AttachToComponent(Pawn->GetRootComponent(), FAttachmentTransformRules::KeepRelativeTransform);
    }
    Slot->SetRelativeTransform(RelativeTransform);
    Slot->SetStaticMesh(NewMesh);
    Slot->SetVisibility(NewMesh != nullptr, true);
    if (NewMesh)
    {
        Slot->OverrideMaterials.Reset();
        // 挂载即恢复该外设的登记质量（与投放用同一张真源表）
        Slot->SetMassOverrideInKg(NAME_None, ResolveMeshMass(NewMesh), true);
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
        const bool mounted = mesh != nullptr && slot->GetAttachParent() != nullptr;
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
             << "\"dropped\":" << ((mesh != nullptr && !mounted) ? "true" : "false") << "}";
    }
    json << "]}";
    OutJson = json.str();
}
