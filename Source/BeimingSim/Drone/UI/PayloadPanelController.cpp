#include "Drone/UI/PayloadPanelController.h"

// BEIMING patch: 外设挂载面板生命周期控制器（见头文件说明）

#include "Drone/UI/DroneEquipWidget.h"
// 外设挂载服务（游戏侧直调 BeimingPayload 共享核心）
#include "Drone/Services/DronePayloadService.h"
#include "Beiming/BeimingPayload.h" // 订阅挂载状态变更广播（RPC 分离/挂载时自动刷新）
#include "Core/ActorQuery.h"
#include "Vehicles/Multirotor/FlyingPawn.h" // FindFirstActor 与服务调用需完整类型
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Blueprint/UserWidget.h"

// 面板操作目标固定为当前机型 Pawn（菜单里只有一架无人机）
AFlyingPawn* FindDronePawn(UObject* Context)
{
    return BeimingQuery::FindFirstActor<AFlyingPawn>(Context->GetWorld());
}

bool UPayloadPanelController::IsPanelOpen() const
{
    return Widget && Widget->IsPanelOpen();
}

void UPayloadPanelController::OpenPanel(const FString& PanelTitle)
{
    if (!Widget)
    {
        Widget = CreateWidget<UDroneEquipWidget>(GetWorld(), UDroneEquipWidget::StaticClass());
    }
    if (!Widget)
    {
        UE_LOG(LogTemp, Warning, TEXT("PayloadPanel: 外设挂载面板创建失败"));
        return;
    }
    if (Widget->IsPanelOpen())
    {
        // 重复点击：刷新状态即可（挂架状态可能已变化）
        RefreshPanel();
        return;
    }
    // 委托只绑定一次：Widget 跨开关复用，重复 AddDynamic 会触发
    // TMulticastScriptDelegate 的 Ensure（同一委托重复加入调用列表）
    if (!Widget->OnUnmountRequested.IsAlreadyBound(this, &UPayloadPanelController::HandleUnmount))
    {
        Widget->OnUnmountRequested.AddDynamic(this, &UPayloadPanelController::HandleUnmount);
        Widget->OnMountRequested.AddDynamic(this, &UPayloadPanelController::HandleMount);
        Widget->OnCloseRequested.AddDynamic(this, &UPayloadPanelController::HandleClose);
    }
    if (!bPayloadChangeBound)
    {
        // 订阅共享核心的状态变更广播：外部 RPC 分离/挂载时面板自动刷新，
        // 无需重开面板。AddUObject 走弱引用（GC 安全），仅绑一次。
        FBeimingPayload::OnPayloadChanged.AddUObject(this, &UPayloadPanelController::HandlePayloadChanged);
        bPayloadChangeBound = true;
    }
    Widget->OpenPanel(PanelTitle);
    RefreshPanel();
}

void UPayloadPanelController::ClosePanel()
{
    if (Widget && Widget->IsPanelOpen())
    {
        Widget->ClosePanel();
    }
}

void UPayloadPanelController::RefreshPanel()
{
    if (!Widget || !Widget->IsPanelOpen())
    {
        return;
    }

    // 挂架状态（与 PayloadSlots.h 槽位顺序一一对应：0=左 1=右）
    AFlyingPawn* Pawn = FindDronePawn(this);
    TArray<FDronePayloadService::FDroneSlotStatus> Statuses;
    FDronePayloadService::GetSlotStatuses(Pawn, Statuses);

    TArray<FString> StatusTexts;
    TArray<bool> MountedFlags;
    for (const FDronePayloadService::FDroneSlotStatus& Status : Statuses)
    {
        FString Text;
        if (!Pawn)
        {
            Text = TEXT("无人机未就绪");
        }
        else if (Status.bMounted)
        {
            // 质量在可装清单里已有展示, 卡片上只留资产名避免超宽溢出
            Text = FString::Printf(TEXT("已挂载: %s"), *Status.AssetName);
        }
        else
        {
            // 卸下/分离后槽位即空挂（外设已不在飞机上）
            Text = TEXT("空挂");
        }
        StatusTexts.Add(Text);
        MountedFlags.Add(Status.bMounted);
    }
    Widget->RefreshStatus(StatusTexts, MountedFlags);

    // 可装外设清单（来自 PayloadDeviceCatalog.h 真源，质量一并展示）
    TArray<FDronePayloadService::FDronePayloadItem> Items;
    FDronePayloadService::GetPayloadCatalog(Items);
    TArray<FString> ItemNames;
    TArray<FString> ItemMassTexts;
    for (const FDronePayloadService::FDronePayloadItem& Item : Items)
    {
        ItemNames.Add(Item.DisplayName);
        ItemMassTexts.Add(FString::Printf(TEXT("%.1f kg"), Item.MassKg));
    }
    Widget->RefreshCatalog(ItemNames, ItemMassTexts);
}

void UPayloadPanelController::HandleUnmount(int32 SlotIndex)
{
    FString Error;
    // 卸下语义：外设从场景中消失，槽位清空（不生成落体；分离仅由外部 RPC 触发）
    if (FDronePayloadService::UnmountSlot(FindDronePawn(this), SlotIndex, Error))
    {
        UE_LOG(LogTemp, Log, TEXT("PayloadPanel: 挂架 %d 已卸下"), SlotIndex);
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("PayloadPanel: 挂架 %d 卸下失败: %s"), SlotIndex, *Error);
    }
    RefreshPanel();
}

void UPayloadPanelController::HandleMount(int32 ItemIndex, int32 SlotIndex)
{
    // 清单下标解析资产（LoadObject 在游戏线程，面板点击本就在游戏线程）
    TArray<FDronePayloadService::FDronePayloadItem> Items;
    FDronePayloadService::GetPayloadCatalog(Items);
    if (!Items.IsValidIndex(ItemIndex))
    {
        UE_LOG(LogTemp, Warning, TEXT("PayloadPanel: 外设清单下标 %d 非法"), ItemIndex);
        return;
    }
    UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Items[ItemIndex].AssetPath);
    if (!Mesh)
    {
        UE_LOG(LogTemp, Warning, TEXT("PayloadPanel: 外设资产加载失败: %s"), *Items[ItemIndex].AssetPath);
        return;
    }
    FString Error;
    if (FDronePayloadService::MountSlot(FindDronePawn(this), SlotIndex, Mesh, Error))
    {
        UE_LOG(LogTemp, Log, TEXT("PayloadPanel: %s 已装入挂架 %d"), *Items[ItemIndex].DisplayName, SlotIndex);
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("PayloadPanel: 装入挂架 %d 失败: %s"), SlotIndex, *Error);
    }
    RefreshPanel();
}

void UPayloadPanelController::BeginDestroy()
{
    if (bPayloadChangeBound)
    {
        FBeimingPayload::OnPayloadChanged.RemoveAll(this);
        bPayloadChangeBound = false;
    }
    Super::BeginDestroy();
}

void UPayloadPanelController::HandleClose()
{
    ClosePanel();
}

void UPayloadPanelController::HandlePayloadChanged()
{
    // RPC 分离/挂载等外部路径改变了槽位状态：面板开着就立即刷新，关着无操作
    RefreshPanel();
}
