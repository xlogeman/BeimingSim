#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "DroneEquipWidget.generated.h"

class UBorder;
class UButton;
class UCanvasPanel;
class UTextBlock;
class UVerticalBox;

/**
 * 外设挂载面板内的动作按钮转发控件（仿 ControlTargetCategoryWidget 模式）：
 * 持有 (ParamA, ParamB) 两个下标（如 槽位下标 / 清单条目下标），点击时经
 * 动态委托向上播发，父面板不需要为每行写固定槽位 UFUNCTION。
 */
UCLASS()
class BEIMINGSIM_API UDroneEquipActionWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnEquipAction, int32, ParamA, int32, ParamB);

    FOnEquipAction OnAction;

    /** 构建按钮；Label 为按钮文字，Tip 为 tooltip */
    void SetupAction(int32 InParamA, int32 InParamB, const FString& Label, const FString& Tip,
        bool bPrimary = false, bool bDanger = false);

protected:
    UFUNCTION() void HandleClicked();

private:
    int32 ParamA = INDEX_NONE;
    int32 ParamB = INDEX_NONE;
};

/**
 * 外设挂载面板（纯 C++ 构建 UMG，风格对齐角色背包面板）：
 * 居中面板 = 标题行（机型名 + 关闭按钮）+ 左右两个挂架卡片 + 可装外设清单。
 * 挂架卡片显示当前挂载物（资产名/质量）与状态，提供"卸下"（外设从场景消失，
 * 不生成落体）与"恢复默认"（装入蓝图默认外设，重新生成）两个操作；
 * 清单每行提供"装入左/右挂架"按钮（全新生成语义）。
 * "抛投"（生成独立落体实体）不在此面板触发，仅由外部 RPC 协议 dropPayload 触发。
 * 面板只负责展示与广播，实际卸下/装入由 ControlTargetSwitcher 调
 * FDronePayloadService 执行后回调 RefreshStatus 刷新显示。
 */
UCLASS()
class BEIMINGSIM_API UDroneEquipWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    /** SlotIndex 遵循 PayloadSlots.h 槽位顺序（0=左 1=右） */
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPayloadDropRequested, int32, SlotIndex);
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPayloadRestoreRequested, int32, SlotIndex);
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnPayloadMountRequested, int32, ItemIndex, int32, SlotIndex);
    DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnPayloadCloseRequested);

    /** 点击挂架卡片"卸下"（外设从场景中消失，不生成落体） */
    FOnPayloadDropRequested OnDropRequested;

    /** 点击挂架卡片"恢复默认"（装入蓝图默认外设，重新生成） */
    FOnPayloadRestoreRequested OnRestoreRequested;

    /** 点击清单条目"装入左/右挂架"（ItemIndex 对应可装清单顺序） */
    FOnPayloadMountRequested OnMountRequested;

    /** 请求关闭面板（关闭按钮/遮罩点击） */
    FOnPayloadCloseRequested OnCloseRequested;

    /** 构建界面；需在 AddToViewport 之前调用一次 */
    void BuildPanel();

    /** 打开面板并显示机型名 */
    void OpenPanel(const FString& InModelName);

    /** 用服务侧读取的挂架状态刷新卡片显示：状态文字/挂载态/可恢复默认标志
     *  均按槽位顺序一一对应 */
    void RefreshStatus(const TArray<FString>& InStatusTexts, const TArray<bool>& InMountedFlags,
        const TArray<bool>& InRestoreFlags);

    /** 用可装外设清单重建清单行（打开面板或清单变化时调用） */
    void RefreshCatalog(const TArray<FString>& InItemNames, const TArray<FString>& InItemMassTexts);

    void ClosePanel();
    bool IsPanelOpen() const { return bOpen; }

protected:
    UFUNCTION() void HandleCloseClicked();
    UFUNCTION() void HandleDimClicked();
    UFUNCTION() void HandleDropAction(int32 ParamA, int32 ParamB);
    UFUNCTION() void HandleRestoreAction(int32 ParamA, int32 ParamB);
    UFUNCTION() void HandleMountAction(int32 ParamA, int32 ParamB);

private:
    /** 构建一个挂架卡片（Border + 标题/状态/按钮行），返回 Border */
    UBorder* MakeSlotCard(const FString& Title, int32 SlotIndex);

    UPROPERTY()
    UCanvasPanel* RootCanvas = nullptr;

    UPROPERTY()
    TObjectPtr<UBorder> PanelBorder = nullptr;

    UPROPERTY()
    TObjectPtr<UTextBlock> TitleLabel = nullptr;

    /** 每个挂架卡片的状态行文字（与槽位下标一一对应） */
    UPROPERTY()
    TArray<TObjectPtr<UTextBlock>> SlotStatusLabels;

    /** 每个挂架卡片的"卸下"/"恢复默认"动作按钮（按挂载态置灰用） */
    UPROPERTY()
    TArray<TObjectPtr<UDroneEquipActionWidget>> SlotDropActions;
    UPROPERTY()
    TArray<TObjectPtr<UDroneEquipActionWidget>> SlotRestoreActions;

    UPROPERTY()
    UVerticalBox* CatalogBox = nullptr;

    FString ModelName;
    bool bOpen = false;
};
