#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ControlTargetEntryData.h"
#include "Core/Types/ControlTypes.h"
#include "Switch/UI/ControlTargetEntryWidget.h"
#include "Switch/UI/ControlTargetCategoryWidget.h"
#include "ControlTargetSwitchWidget.generated.h"

class UBorder;
class UButton;
class UCanvasPanel;
class UCanvasPanelSlot;
class UImage;
class UScrollBox;
class USizeBox;
class UTexture;
class UTextBlock;
class UVerticalBox;

class UControlTargetTooltipWidget;

USTRUCT()
struct FControlTargetList
{
    GENERATED_BODY()

    UPROPERTY(Transient)
    TObjectPtr<UVerticalBox> Box = nullptr;
    int32 Selected = INDEX_NONE;

    UControlTargetEntryWidget* GetRow(int32 Index) const;
    void Highlight(int32 Index);
};

/**
 * 操控对象选择侧滑面板。
 * 纯 C++ 构建 UMG（不需要在编辑器里创建 WBP 资产）：
 * 右侧圆角半透明面板，Tab 展开/收起；顶部类别页签（无人机/人物/车辆/地图），
 * 每个类别下有自己的条目列表；无人机条目含 预览缩略图与机型名，
 * 支持悬停高亮与当前选中机型高亮；点击当前选中机型仍广播（从人物等类别切回
 * 无人机的入口），同机型重复换装由 Switcher 侧守卫忽略。
 * 悬停条目时在菜单面板左侧弹出固定位置的大图预览与机型介绍/参数（不随鼠标移动）。
 *
 * 条目与页签都是独立 UUserWidget，通过带 Index 的委托向上广播，
 * 因此机型/人物数量不再有硬上限，也不需要固定槽位 UFUNCTION。
 */
UCLASS()
class BEIMINGSIM_API UControlTargetSwitchWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDroneModelPicked, int32, Index);
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSettingsRequested, int32, ModelIndex);
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPayloadRequested, int32, ModelIndex);
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnMenuToggled, bool, bOpen);
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnCharacterPicked, int32, Index);
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnCharacterInventoryRequested, int32, Index);
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnVehiclePicked, int32, Index);
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnMapPicked, int32, Index);

    /** 点击某个机型按钮时广播（参数为按钮下标） */
    FOnDroneModelPicked OnModelPicked;

    /** 点击某机型条目行尾"设置"按钮时广播（参数为机型下标） */
    FOnSettingsRequested OnSettingsRequested;

    /** 点击某机型条目行尾"挂载"按钮时广播（参数为机型下标），菜单保持展开 */
    FOnPayloadRequested OnPayloadRequested;

    /** 菜单展开/收起时广播（收起时用于联动关闭 settings.json 配置面板） */
    FOnMenuToggled OnMenuToggled;

    /** 点击某个人物条目时广播（参数为条目下标） */
    FOnCharacterPicked OnCharacterPicked;

    /** 点击某人物条目行尾"背包"按钮时广播（参数为人物下标） */
    FOnCharacterInventoryRequested OnCharacterInventoryRequested;

    /** 点击某个车辆条目时广播（参数为条目下标） */
    FOnVehiclePicked OnVehiclePicked;

    /** 点击某个地图条目时广播（参数为条目下标） */
    FOnMapPicked OnMapPicked;

    void BuildMenu();
    void SetEntries(EControlCategory Category, TArray<FControlTargetEntryData> Entries);
    void HighlightEntry(EControlCategory Category, int32 Index);
    UTexture* GetThumbnail(EControlCategory Category, int32 Index) const;

    /** 切换当前显示的类别页，不广播委托（页签下标契约见 Core/Types/ControlTypes.h） */
    void SetCategory(EControlCategory Category);

    /** 展开/收起面板（带滑动动画） */
    void ToggleMenu();

    /** 菜单是否处于展开状态（ESC 关闭逻辑用） */
    bool IsOpen() const { return bOpen; }

protected:
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

    // 行/页签委托入口：下标由委托携带，不再需要固定槽位函数
    void HandleEntryClicked(int32 Index, EControlCategory Category);
    void HandleEntryHovered(int32 Index, EControlCategory Category);
    UFUNCTION() void HandleEntryUnhovered();
    UFUNCTION() void HandleEntrySettings(int32 Index);
    UFUNCTION() void HandleEntryPayload(int32 Index);
    UFUNCTION() void HandleCharacterBackpack(int32 Index);
    UFUNCTION() void HandleCategoryClicked(int32 Index);
    /** 页签行左右箭头：点击后横向滚动页签区，翻看更多类别 */
    UFUNCTION() void HandleTabScrollLeft();
    UFUNCTION() void HandleTabScrollRight();

private:
    UTextBlock* MakeLabel(const FString& Text, int32 FontSize, FLinearColor Color) const;
    /** 构造页签行左右滚动箭头按钮（返回按钮本体，调用方绑 OnClicked） */
    UButton* MakeTabArrowButton(const FString& Name, const FString& Glyph) const;
    /** 按方向滚动页签区（Dir 为 +1/-1），带边界钳制 */
    void NudgeTabScroll(float Dir);
    void HideTooltip();
    bool CanInteract(EControlCategory Category, int32 Index) const;


    UPROPERTY()
    UCanvasPanel* RootCanvas = nullptr;

    UPROPERTY()
    UCanvasPanelSlot* PanelSlot = nullptr;

    /** 类别页签（与 类别定义 一一对应） */
    UPROPERTY()
    TArray<TObjectPtr<UControlTargetCategoryWidget>> CategoryRows;

    /** 类别页签横向滚动容器（页签多时由左右箭头滚动查看，不再撑宽菜单） */
    UPROPERTY()
    TObjectPtr<UScrollBox> TabScrollBox = nullptr;

    /** 页签区固定可视宽度（px），箭头每次滚动步长同值 */
    static constexpr float TabViewportWidth = 250.f;

    /** 页签滚动动画目标偏移（NativeTick 每帧向其插值） */
    float TabScrollTarget = 0.f;

    /** 页签行左右箭头按钮（按滚动位置边界置灰禁用） */
    UPROPERTY()
    TObjectPtr<UButton> TabArrowLeftBtn = nullptr;
    UPROPERTY()
    TObjectPtr<UButton> TabArrowRightBtn = nullptr;

    UPROPERTY(Transient)
    TArray<FControlTargetList> Lists;
    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> VehicleHintLabel;
    UPROPERTY(Transient)
    TObjectPtr<UControlTargetTooltipWidget> Tooltip;
    UPROPERTY()
    UCanvasPanelSlot* TooltipSlot = nullptr;

    /** 菜单面板 Border（弹窗定位参考：贴其左缘） */
    UPROPERTY()
    TObjectPtr<UBorder> PanelBorder = nullptr;

    EControlCategory SelectedCategory = EControlCategory::Drone;
    bool bOpen = false;
    float CurrentX = 390.f;
    float TargetX = 390.f;
    float PanelWidth = 330.f;
};
