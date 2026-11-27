#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "DroneSwitchWidget.generated.h"

class UButton;
class UBorder;
class UCanvasPanel;
class UCanvasPanelSlot;
class UImage;
class UTexture;
class UTextBlock;
class UVerticalBox;

/** 单条机型参数（名称 + 值），按数组顺序展示 */
USTRUCT(BlueprintType)
struct FDroneModelParam
{
    GENERATED_BODY()

    /** 参数名，如 "轴距"、"最大起飞重量" */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DroneSwitch")
    FString Name;

    /** 参数值，如 "450 mm"、"1.4 kg" */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DroneSwitch")
    FText Value;
};

/** 机型的介绍与参数（悬停预览弹窗内容） */
USTRUCT(BlueprintType)
struct FDroneModelInfo
{
    GENERATED_BODY()

    /** 机型介绍文字，留空则显示兜底文案 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DroneSwitch")
    FText Description;

    /** 参数列表，按数组顺序展示 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DroneSwitch")
    TArray<FDroneModelParam> Params;
};

/**
 * 操控对象选择侧滑面板。
 * 纯 C++ 构建 UMG（不需要在编辑器里创建 WBP 资产）：
 * 左侧圆角半透明面板，Tab 展开/收起；顶部类别页签（无人机/人物/车辆），
 * 每个类别下有自己的条目列表；无人机条目含 3D 预览缩略图与机型名，
 * 支持悬停高亮与当前选中机型高亮；点击当前选中机型仍广播（从人物等类别切回
 * 无人机的入口），同机型重复换装由 Switcher 侧守卫忽略。
 * 悬停条目时在菜单面板左侧弹出固定位置的大图预览与机型介绍/参数（不随鼠标移动）。
 */
UCLASS()
class BEIMINGSIM_API UDroneSwitchWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDroneModelPicked, int32, Index);
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSettingsRequested, int32, ModelIndex);
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnMenuToggled, bool, bOpen);
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnCharacterPicked, int32, Index);

    /** 点击某个机型按钮时广播（参数为按钮下标） */
    FOnDroneModelPicked OnModelPicked;

    /** 点击某机型条目行尾"设置"按钮时广播（参数为机型下标） */
    FOnSettingsRequested OnSettingsRequested;

    /** 菜单展开/收起时广播（收起时用于联动关闭 settings.json 配置面板） */
    FOnMenuToggled OnMenuToggled;

    /** 点击某个人物条目时广播（参数为条目下标） */
    FOnCharacterPicked OnCharacterPicked;

    /** 用机型名与人物名构建菜单，需在 AddToViewport 之前调用；缩略图可稍后用 SetEntryThumbnail/SetCharacterThumbnail 补充 */
    void BuildMenu(const TArray<FString>& InModelNames, const TArray<FString>& InCharacterNames);

    /** 设置某个机型的预览缩略图 */
    void SetEntryThumbnail(int32 Index, UTexture* Thumbnail);

    /** 设置某个人物条目的预览缩略图 */
    void SetCharacterThumbnail(int32 Index, UTexture* Thumbnail);

    /** 设置某个机型的介绍与参数（悬停弹窗内容），需在 AddToViewport 之前调用 */
    void SetEntryInfo(int32 Index, const FDroneModelInfo& Info);

    /** 高亮当前选中的机型条目 */
    void HighlightSelected(int32 Index);

    /** 高亮当前选中的人物条目 */
    void HighlightCharacter(int32 Index);

    /** 切换当前显示的类别页（0=无人机 1=人物 2=车辆占位），不广播委托 */
    void SetCategory(int32 Index);

    /** 展开/收起面板（带滑动动画） */
    void ToggleMenu();

    /** 菜单是否处于展开状态（ESC 关闭逻辑用） */
    bool IsOpen() const { return bOpen; }

protected:
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

    // UButton 的 OnClicked 只支持动态委托，这里用固定槽位的 UFUNCTION 分发（最多 8 个机型）
    UFUNCTION() void OnPick0();
    UFUNCTION() void OnPick1();
    UFUNCTION() void OnPick2();
    UFUNCTION() void OnPick3();
    UFUNCTION() void OnPick4();
    UFUNCTION() void OnPick5();
    UFUNCTION() void OnPick6();
    UFUNCTION() void OnPick7();

    // 悬停/取消悬停也用固定槽位分发（同上；取消悬停统一走 OnEntryUnhover）
    UFUNCTION() void OnHover0();
    UFUNCTION() void OnHover1();
    UFUNCTION() void OnHover2();
    UFUNCTION() void OnHover3();
    UFUNCTION() void OnHover4();
    UFUNCTION() void OnHover5();
    UFUNCTION() void OnHover6();
    UFUNCTION() void OnHover7();
    UFUNCTION() void OnEntryUnhover();
    // 行尾"设置"按钮：固定槽位分发（同上）
    UFUNCTION() void OnSettings0();
    UFUNCTION() void OnSettings1();
    UFUNCTION() void OnSettings2();
    UFUNCTION() void OnSettings3();
    UFUNCTION() void OnSettings4();
    UFUNCTION() void OnSettings5();
    UFUNCTION() void OnSettings6();
    UFUNCTION() void OnSettings7();

    // 类别页签：固定槽位分发（仅 3 个类别）
    UFUNCTION() void OnCategory0();
    UFUNCTION() void OnCategory1();
    UFUNCTION() void OnCategory2();

    // 人物条目：固定槽位分发（最多 4 个人物）
    UFUNCTION() void OnPickChar0();
    UFUNCTION() void OnPickChar1();
    UFUNCTION() void OnPickChar2();
    UFUNCTION() void OnPickChar3();

private:
    UTextBlock* MakeLabel(const FString& Text, int32 FontSize, FLinearColor Color) const;
    UButton* MakeEntryButton(int32 Index);
    void ApplyEntryStyle(int32 Index);
    UButton* MakeCategoryButton(int32 Index);
    void ApplyCategoryStyle(int32 Index);
    UButton* MakeCharacterEntryButton(int32 Index);
    void ApplyCharacterEntryStyle(int32 Index);
    /** 统一的人物选中入口：广播人物下标并收起面板 */
    void RequestPickCharacter(int32 Index);
    /** 统一的选中入口：无效下标直接忽略；点击当前选中机型也广播（切回无人机入口），同机型重复换装由 Switcher 侧忽略 */
    void RequestPick(int32 Index);
    /** 构建悬停预览弹窗（默认隐藏） */
    void MakeTooltipPanel();
    /** 显示第 Index 个机型的悬停预览弹窗 */
    void ShowTooltip(int32 Index);
    /** 隐藏悬停预览弹窗 */
    void HideTooltip();
    /** 统一的设置入口：广播机型下标 */
    void RequestSettings(int32 Index);

    UPROPERTY()
    UCanvasPanel* RootCanvas = nullptr;

    UPROPERTY()
    UCanvasPanelSlot* PanelSlot = nullptr;

    /** 类别页签按钮（与 CategoryNames 一一对应） */
    UPROPERTY()
    TArray<TObjectPtr<UButton>> CategoryButtons;

    /** 无人机条目容器（按类别切换可见性） */
    UPROPERTY()
    TObjectPtr<UVerticalBox> DroneListBox = nullptr;

    /** 人物条目容器（按类别切换可见性） */
    UPROPERTY()
    TObjectPtr<UVerticalBox> CharListBox = nullptr;

    /** 车辆类别占位提示（按类别切换可见性） */
    UPROPERTY()
    TObjectPtr<UTextBlock> VehicleHintLabel = nullptr;

    UPROPERTY()
    TArray<TObjectPtr<UButton>> EntryButtons;

    UPROPERTY()
    TArray<TObjectPtr<UImage>> EntryImages;

    UPROPERTY()
    TArray<TObjectPtr<UTextBlock>> EntryLabels;

    /** 人物条目按钮/缩略图/名称 */
    UPROPERTY()
    TArray<TObjectPtr<UButton>> CharButtons;

    UPROPERTY()
    TArray<TObjectPtr<UImage>> CharImages;

    UPROPERTY()
    TArray<TObjectPtr<UTextBlock>> CharLabels;

    /** 与条目一一对应的机型缩略图纹理（悬停弹窗用大图） */
    UPROPERTY(Transient)
    TArray<TObjectPtr<UTexture>> EntryTextures;

    /** 与条目一一对应的机型介绍/参数 */
    TArray<FDroneModelInfo> EntryInfos;

    // ---- 悬停预览弹窗 ----
    UPROPERTY()
    TObjectPtr<UBorder> TooltipBorder = nullptr;

    UPROPERTY()
    UCanvasPanelSlot* TooltipSlot = nullptr;

    /** 菜单面板 Border（弹窗定位参考：贴其左缘） */
    UPROPERTY()
    TObjectPtr<UBorder> PanelBorder = nullptr;

    UPROPERTY()
    TObjectPtr<UImage> TooltipImage = nullptr;

    UPROPERTY()
    TObjectPtr<UTextBlock> TooltipNameLabel = nullptr;

    UPROPERTY()
    TObjectPtr<UTextBlock> TooltipDescLabel = nullptr;

    UPROPERTY()
    TObjectPtr<UVerticalBox> TooltipParamBox = nullptr;

    TArray<FString> ModelNames;
    /** 人物条目显示名（与 CharButtons 一一对应） */
    TArray<FString> CharacterNames;
    int32 SelectedIndex = 0;
    /** 当前选中的类别页（0=无人机 1=人物 2=车辆占位） */
    int32 SelectedCategory = 0;
    /** 当前选中的某些型人物条目（-1 为未选中） */
    int32 SelectedCharIndex = -1;
    bool bOpen = false;
    float CurrentX = 390.f;
    float TargetX = 390.f;
    float PanelWidth = 330.f;
};
