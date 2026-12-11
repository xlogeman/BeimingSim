#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Config/Types/SimSettingsTypes.h"
#include "Config/UI/SimSettingsParamRowWidget.h"
#include "Types/SlateEnums.h"
#include "SimSettingsWidget.generated.h"

class ASimConfigManager;
class USimAddDeviceTabWidget;
class USimConfirmDialogWidget;
class UBorder;
class UButton;
class UComboBoxString;
class UCanvasPanel;
class UCanvasPanelSlot;
class UEditableTextBox;
class UHorizontalBox;
class UTextBlock;
class UVerticalBox;

/**
 * settings.json 配置面板（纯 C++ 构建 UMG，无需 WBP 资产，样式与 ControlTargetSwitchWidget 一致）。
 * 由机型选择菜单内各机型条目的"设置"按钮呼出，屏幕居中显示（淡入淡出）。
 * 仅编辑 settings.json：下拉框选择可编辑对象条目（根设置/载具/相机/传感器…），
 * 修改参数后"保存"一次写入文件，再经 ApplySavedSettingsHot
 * 原地热换装生效（设备热插拔/参数更新，无卡顿；失败回退重建 SimMode）。
 * 从某机型条目呼出且 settings 中存在同名载具条目时，自动选中该载具。
 * 环境调节（天气/风/FOV/时间等）在独立的 SimEnvironmentWidget（O 键呼出）。
 *
 * 每个参数由独立的 USimSettingsParamRowWidget 持有值控件，
 * 面板不再维护 SensorChecks/SensorTexts/SensorRowTypes 三条下标对齐数组。
 */
UCLASS()
class BEIMINGSIM_API USimSettingsWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    /** 构建面板并绑定管理器，需在 AddToViewport 之前调用 */
    void BuildPanel(ASimConfigManager* InManager);

    /** 从 settings.json 回读刷新条目参数显示（json 可能被手工编辑过） */
    void RefreshFromSettings();

    /** 展开面板并尽量选中指定名称的条目（如机型对应的载具）；名称为空/未命中则保持当前选中 */
    void OpenPanel(const FString& PreferEntryName = TEXT(""));

    /** 展开/收起面板（居中淡入淡出） */
    void TogglePanel();

    /** 收起面板（机型菜单关闭时联动调用） */
    void ClosePanel() { bOpen = false; }

    /** 面板是否处于展开状态（ESC 关闭逻辑用） */
    bool IsOpen() const { return bOpen; }

protected:
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

    UFUNCTION() void OnSave();
    UFUNCTION() void OnCloseClicked();

    // ---- settings 对象编辑区（写回 settings.json → ApplySavedSettingsHot 热换装生效）----
    UFUNCTION() void OnEntrySelected(FString SelectedItem, ESelectInfo::Type SelectionType);
    UFUNCTION() void OnAddDeviceClicked();
    /** 弹确认框（校验可删后），真正删除在确认按钮回调 OnConfirmRemoveClicked */
    UFUNCTION() void OnRemoveDeviceClicked();
    UFUNCTION() void OnConfirmRemoveClicked();
    UFUNCTION() void OnCancelRemoveClicked();
    UFUNCTION() void OnTabConfigClicked();
    UFUNCTION() void OnTabAddDeviceClicked();

private:
    UButton* MakeButton(const FString& Text, bool bPrimary = false, bool bDanger = false);
    UTextBlock* MakeLabel(const FString& Text, int32 FontSize, FLinearColor Color, bool bBold = false) const;
    void AddSectionHeader(UVerticalBox* Parent, const FString& Title);
    /** 构建"settings 对象"选项卡（滚动区内）：条目下拉框 + 参数键值行 */
    void AddEntrySection(UVerticalBox* Content);
    /** 构建顶部选项卡按钮行（参数配置 / 添加设备），切换显示对应选项卡内容 */
    void AddTabButtons(UVerticalBox* FixedArea);
    /** 切换选项卡（0 参数配置 / 1 添加设备），同步内容区与"保存"行显隐 */
    void SetActiveTab(int32 Index);
    /** 按当前选中条目重建参数键值行（有暂存修改时以暂存值覆盖显示，见 PendingEdits） */
    void RebuildParamRows();
    /** 重新拉取当前生效 settings 文件的条目列表并重建下拉框选项（文件可能已被切换/外部编辑） */
    void ReloadEntryList();
    /** 选中指定显示名的条目并重建参数行；名称为空或未命中时保持当前选中，返回是否命中 */
    bool SelectEntryByName(const FString& Name);
    /** 从 EntryRefs 中找到显示名对应的条目下标；未命中返回 INDEX_NONE */
    int32 FindEntryIndexByName(const FString& Name) const;
    /**
     * 收集当前参数行里被用户改过的值（与 EntryParams 原值逐行比较）；
     * 无任何修改时返回 false
     */
    bool CollectEditedParams(TArray<FSimSettingParam>& OutParams) const;
    /**
     * 把当前条目的未保存修改暂存到 PendingEdits（切换条目/保存前调用，保证多条目
     * 修改一次"保存并重建"全部落盘）。无实际修改时不暂存
     */
    void StashCurrentEntryEdits();
    void SetStatusText(const FString& Text);
    /**
     * 更新面板标题。机型名显示优先级：参数非空用参数（如选中载具条目），
     * 否则回落到 PanelModelName（打开面板的机型，选中任何条目都保持显示）；
     * 两者皆空时只显示基础标题"settings.json 配置"
     */
    void SetTitle(const FString& ModelName);

    UPROPERTY()
    UCanvasPanel* RootCanvas = nullptr;

    UPROPERTY()
    UCanvasPanelSlot* PanelSlot = nullptr;

    /** 面板根 Border（居中显示 + 淡入淡出动画作用对象） */
    UPROPERTY()
    TObjectPtr<UBorder> PanelRoot = nullptr;

    UPROPERTY()
    TObjectPtr<UTextBlock> StatusLabel = nullptr;

    /** 面板标题（选中载具条目时附加显示机型名） */
    UPROPERTY()
    TObjectPtr<UTextBlock> TitleLabel = nullptr;

    // ---- 选项卡 ----
    UPROPERTY()
    TObjectPtr<UButton> TabConfigBtn = nullptr;

    UPROPERTY()
    TObjectPtr<UButton> TabAddDeviceBtn = nullptr;

    /** 选项卡 0：参数配置内容（条目下拉框 + 参数行） */
    UPROPERTY()
    TObjectPtr<UVerticalBox> ConfigTabBox = nullptr;

    int32 ActiveTab = 0;

    // ---- settings 对象编辑区 ----
    UPROPERTY()
    TObjectPtr<UComboBoxString> EntryCombo = nullptr;

    UPROPERTY()
    TObjectPtr<UVerticalBox> ParamRowsBox = nullptr;

    /** 参数行（与 EntryParams 一一对应，值由各行自己持有） */
    UPROPERTY()
    TArray<TObjectPtr<USimSettingsParamRowWidget>> ParamRows;

    // ---- 固定操作区"保存/删除设备"按钮行（仅参数配置选项卡可见，见 SetActiveTab）----
    UPROPERTY()
    TObjectPtr<UHorizontalBox> SaveButtonRow = nullptr;

    /** 添加设备选项卡子 Widget（表单/参数行自持，宿主经 Getter 与 ResetForm 访问） */
    UPROPERTY()
    TObjectPtr<USimAddDeviceTabWidget> AddDeviceTab = nullptr;

    /** 删除确认弹窗子 Widget（遮罩 + 居中小框，Open/Close 显隐，确认/取消经委托回调） */
    UPROPERTY()
    TObjectPtr<USimConfirmDialogWidget> ConfirmDialog = nullptr;

    /** 确认框待删除的设备条目（点击"删除设备"时记录，确认后清空） */
    FSimSettingsEntry PendingRemoveEntry;

    /** 当前条目的参数列表（与 ParamRows 一一对应） */
    TArray<FSimSettingParam> EntryParams;
    /** 候选条目列表（与下拉框选项一一对应） */
    TArray<FSimSettingsEntry> EntryRefs;
    FSimSettingsEntry CurrentEntryRef;

    /** 暂存的待添加设备（"添加设备"选项卡暂存，点"保存"才写入 settings.json 并热生效） */
    struct FPendingNewDevice
    {
        FString VehicleName;
        FString DeviceName;
        /** 添加设备下拉框的设备编号（100+ 为相机） */
        int32 DeviceCode = 0;
        /** 左侧参数配置列表的显示名（"载具 › 设备名（待保存）"） */
        FString DisplayName;
        TArray<FSimSettingParam> Params;
    };
    TArray<FPendingNewDevice> PendingNewDevices;
    /** 按显示名查找暂存设备；未命中返回 INDEX_NONE */
    int32 FindPendingDeviceIndex(const FString& DisplayName) const;
    /** 按载具名+设备名查找暂存设备（重名保护用）；未命中返回 INDEX_NONE */
    int32 FindPendingDeviceIndex(const FString& VehicleName, const FString& DeviceName) const;

    /** 单个条目的未保存修改（条目 + 当时的完整参数值） */
    struct FSimPendingEntryEdit
    {
        FSimSettingsEntry Entry;
        TArray<FSimSettingParam> Params;
    };
    /**
     * 按条目显示名暂存的未保存修改：切换条目时行控件会被销毁，
     * 修改值先暂存到这里，切回时覆盖显示，"保存并重建"时全部条目一次写回。
     * 保存成功后清空
     */
    TMap<FString, FSimPendingEntryEdit> PendingEdits;
    /** 暂存修改所属的 settings 文件路径：机型"设置"按钮会切换生效文件，换文件后旧暂存作废 */
    FString PendingEditsFilePath;
    /** 当前参数行（EntryParams/ParamRows）构建时的生效文件路径：行总是反映"某个文件
     * 的某次快照 + 用户编辑"，切换生效文件后旧行不再属于当前文件，其编辑值不得
     * 暂存（否则会把上一个机型的编辑覆盖到新机型的显示/写回上） */
    FString RowsBuiltFilePath;

    /** 面板关联机型（机型条目"设置"按钮呼出时记录），标题始终显示它，随条目切换不丢失 */
    FString PanelModelName;

    TWeakObjectPtr<ASimConfigManager> Manager;

    bool bOpen = false;
    /** 面板透明度（0 收起 → 1 展开，淡入淡出） */
    float CurrentAlpha = 0.f;
};
