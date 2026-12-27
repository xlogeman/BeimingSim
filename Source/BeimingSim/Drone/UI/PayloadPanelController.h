#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "PayloadPanelController.generated.h"

class UDroneEquipWidget;

/**
 * 外设挂载面板控制器：持有 DroneEquipWidget 的创建、委托绑定与状态刷新，
 * 面板只负责展示与广播，实际卸下/装入经 FDronePayloadService 在游戏线程执行。
 */
UCLASS()
class BEIMINGSIM_API UPayloadPanelController : public UObject
{
    GENERATED_BODY()

public:
    /** 挂载面板是否处于展开状态（由面板管理器查询） */
    bool IsPanelOpen() const;

    /** 打开面板（已开则仅刷新状态）。PanelTitle 为机型显示名，用于面板标题 */
    void OpenPanel(const FString& PanelTitle);

    /** 关闭面板（已关闭时无操作） */
    void ClosePanel();

    /** 析构前解绑 FBeimingPayload::OnPayloadChanged 裸指针委托，防止悬垂 */
    virtual void BeginDestroy() override;

private:
    /** 从 FDronePayloadService 读取挂架状态与可装清单并刷新面板显示 */
    void RefreshPanel();

    UFUNCTION()
    void HandleUnmount(int32 SlotIndex);
    UFUNCTION()
    void HandleMount(int32 ItemIndex, int32 SlotIndex);
    /** 订阅 FBeimingPayload::OnPayloadChanged：外部 RPC 改变槽位状态时刷新面板 */
    void HandlePayloadChanged();

    /** 面板（首次打开时创建，之后复用） */
    UPROPERTY()
    TObjectPtr<UDroneEquipWidget> Widget = nullptr;

    /** 是否已订阅 FBeimingPayload::OnPayloadChanged（面板关闭时也保持订阅，刷新内部有开态守卫） */
    bool bPayloadChangeBound = false;
};
