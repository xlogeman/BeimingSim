#include "Drone/Services/DroneAppearanceApplier.h"

#include "Engine/World.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/RotatingMovementComponent.h"

#include "Vehicles/Multirotor/FlyingPawn.h"
#include "Beiming/BeimingPayload.h"
#include "Payload/Runtime/PayloadRuntimeState.h"
#include "Payload/Registry/PayloadSlots.h" // BEIMING patch: 外设挂载槽位名单 (与 payload RPC 共用真源)

void FDroneAppearanceApplier::Apply(AFlyingPawn* Pawn, UClass* SourceClass, UWorld* World)
{
    if (!Pawn || !SourceClass || !World)
    {
        return;
    }

    // 注意：蓝图 CDO 上不包含在蓝图编辑器里添加的组件（SCS 组件只在实例构造时创建），
    // 因此这里临时生成一个实例来读取装配状态，读完立刻销毁（同帧内，不会渲染出来）
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Params.ObjectFlags |= RF_Transient;
    AActor* Source = World->SpawnActor<AActor>(SourceClass, FTransform::Identity, Params);
    if (!Source)
    {
        UE_LOG(LogTemp, Warning, TEXT("ControlSwitcher: 生成机型 %s 的临时实例失败"),
            *SourceClass->GetName());
        return;
    }

    // 1. 机身：把蓝图根组件的网格套到当前 Pawn 的根组件（碰撞跟随网格资产）
    if (UStaticMeshComponent* LiveRoot = Cast<UStaticMeshComponent>(Pawn->GetRootComponent()))
    {
        if (const UStaticMeshComponent* SourceRoot = Cast<UStaticMeshComponent>(Source->GetRootComponent()))
        {
            if (SourceRoot->GetStaticMesh())
            {
                LiveRoot->SetStaticMesh(SourceRoot->GetStaticMesh());
            }
            // 同步机身缩放：各机型蓝图（含缩小版 BP_FlyingPawn）的体型差异
            // 必须跟随各自蓝图，否则换装后沿用旧 Pawn 的组件缩放导致全部变小
            LiveRoot->SetWorldScale3D(SourceRoot->GetComponentScale());
            // 同步材质覆盖：蓝图里在组件 Elements 槽位指定的配色必须一并复制，
            // 否则 Pawn 上残留的旧材质会盖住新网格自带的配色
            LiveRoot->OverrideMaterials = SourceRoot->OverrideMaterials;
            LiveRoot->MarkRenderStateDirty();
        }
    }

    // 2. 旋翼槽位：按 Rotation0~3 逐个复制蓝图里对应桨叶的网格/位置/可见性
    for (int32 i = 0; i < 4; ++i)
    {
        const FName RotName = FName(*FString::Printf(TEXT("Rotation%d"), i));

        URotatingMovementComponent* LiveRot = nullptr;
        TArray<URotatingMovementComponent*> LiveRots;
        Pawn->GetComponents<URotatingMovementComponent>(LiveRots);
        for (URotatingMovementComponent* Comp : LiveRots)
        {
            if (Comp->GetFName() == RotName)
            {
                LiveRot = Comp;
                break;
            }
        }
        UStaticMeshComponent* LiveBlade = LiveRot ? Cast<UStaticMeshComponent>(LiveRot->UpdatedComponent) : nullptr;
        if (!LiveBlade)
        {
            continue;
        }

        URotatingMovementComponent* SourceRot = nullptr;
        TArray<URotatingMovementComponent*> SourceRots;
        Source->GetComponents<URotatingMovementComponent>(SourceRots);
        for (URotatingMovementComponent* Comp : SourceRots)
        {
            if (Comp->GetFName() == RotName)
            {
                SourceRot = Comp;
                break;
            }
        }
        UStaticMeshComponent* SourceBlade = SourceRot ? Cast<UStaticMeshComponent>(SourceRot->UpdatedComponent) : nullptr;

        if (SourceBlade && SourceBlade->GetStaticMesh())
        {
            LiveBlade->SetStaticMesh(SourceBlade->GetStaticMesh());
            LiveBlade->SetRelativeTransform(SourceBlade->GetRelativeTransform());
            LiveBlade->SetVisibility(SourceBlade->IsVisible(), true);
            // 同步桨叶的材质覆盖，避免沿用 AirSim 原配色
            LiveBlade->OverrideMaterials = SourceBlade->OverrideMaterials;
            LiveBlade->MarkRenderStateDirty();
        }
        else
        {
            // 蓝图里该槽位为空：清空并隐藏
            LiveBlade->SetStaticMesh(nullptr);
            LiveBlade->SetVisibility(false, true);
        }
    }

    // 3. 外设挂载槽位：按 PayloadSlots.h 名单逐个复制网格/相对变换/可见性/材质。
    //    活 Pawn 与临时实例两侧按名字匹配；根组件缩放已在第 1 步同步，
    //    且两侧组件同挂在根组件下，直接复制相对变换即对位。
    //    BEIMING patch: 新语义下槽位组件恒挂接（卸下/抛投只清网格体不解除挂接），
    //    此处仍保留防御性重挂回（旧版本残留/蓝图异常时兜底），随后相对变换被覆盖。
    //    注意：源蓝图的这些组件须保持 Simulate Physics 关闭（临时实例
    //    AlwaysSpawn 落场，若开物理会先坠地导致读到错误变换）。
    for (int32 SlotIndex = 0; SlotIndex < AirSimPayload::kSlotCount; ++SlotIndex)
    {
        const FName SlotName = FName(AirSimPayload::kSlotNames[SlotIndex]);
        auto FindByName = [](AActor* Actor, const FName& Name) -> UStaticMeshComponent* {
            TArray<UStaticMeshComponent*> Comps;
            Actor->GetComponents<UStaticMeshComponent>(Comps);
            for (UStaticMeshComponent* Comp : Comps)
            {
                if (Comp->GetFName() == Name)
                {
                    return Comp;
                }
            }
            return nullptr;
        };

        UStaticMeshComponent* LiveSlot = FindByName(Pawn, SlotName);
        UStaticMeshComponent* SourceSlot = FindByName(Source, SlotName);
        if (!LiveSlot)
        {
            continue;
        }

        // 投放残留修复：槽位已脱离机体时先挂回根组件并关物理（恢复蓝图默认挂接态）
        if (LiveSlot->GetAttachParent() == nullptr && Pawn->GetRootComponent())
        {
            LiveSlot->SetSimulatePhysics(false);
            LiveSlot->AttachToComponent(Pawn->GetRootComponent(),
                FAttachmentTransformRules::KeepRelativeTransform);
        }

        UPayloadRuntimeState::Release(LiveSlot);
        if (SourceSlot)
        {
            // 相对变换无条件复制（含空槽）: 槽位三机型共用同一 Pawn 组件,
            // 且装入语义是"沿用槽位当前变换", 变换不同步会串成其它机型的挂载位
            LiveSlot->SetRelativeTransform(SourceSlot->GetRelativeTransform());
            LiveSlot->SetStaticMesh(SourceSlot->GetStaticMesh());
            LiveSlot->SetVisibility(SourceSlot->IsVisible() && SourceSlot->GetStaticMesh() != nullptr, true);
            LiveSlot->OverrideMaterials = SourceSlot->OverrideMaterials;
            LiveSlot->MarkRenderStateDirty();
        }
        else
        {
            // 活 Pawn 上存在而源蓝图没有该槽位组件: 清空并隐藏
            LiveSlot->SetStaticMesh(nullptr);
            LiveSlot->SetVisibility(false, true);
        }
        UPayloadRuntimeState::Initialize(LiveSlot);
    }

    Source->Destroy();
    FBeimingPayload::OnPayloadChanged.Broadcast();
}
