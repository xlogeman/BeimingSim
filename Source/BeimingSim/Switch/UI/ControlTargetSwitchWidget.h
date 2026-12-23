#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Drone/Types/DroneTypes.h"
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

/**
 * 操控对象选择侧滑面板。
 * 纯 C++ 构建 UMG（不需要在编辑器里创建 WBP 资产）：
 * 左侧圆角半透明面板，Tab 展开/收起；顶部类别页签（无人机/人物/车辆），
 * 每个类别下有自己的条目列表；无人机条目含 3D 预览缩略图与机型名，
 * 支持悬停高亮与当前选中机型高亮；点击当前选中机型仍广播（从人物等类别切回
 * 无人机的入口），同机型重复换装由 Switcher 侧守卫忽略。
 * 悬停条目时在菜单面板左侧弹出固定位置的大图预览与机型介绍/参数（不随鼠标移动）。
 *
 * 条目与页签都是独立 UUserWidget，通过带 Index 的动态委托向上广播，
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

    /** 用机型名与人物名构建菜单，需在 AddToViewport 之前调用；缩略图可稍后用 SetEntryThumbnail/SetCharacterThumbnail 补充 */
    void BuildMenu(const TArray<FString>& InModelNames, const TArray<FString>& InCharacterNames);

    /** 构建车辆条目（需在 BuildMenu 之后、AddToViewport 之前调用；为空时车辆页回退为占位提示） */
    void SetVehicleEntries(const TArray<FString>& InVehicleNames);

    /** 构建地图条目（需在 BuildMenu 之后、AddToViewport 之前调用） */
    void SetMapEntries(const TArray<FString>& InMapNames);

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

    /** 高亮当前选中的车辆条目 */
    void HighlightVehicle(int32 Index);

    /** 高亮当前所在的地图条目 */
    void HighlightMap(int32 Index);

    /** 设置车辆条目的预览缩略图（车辆类别目前固定一条，Index 恒 0） */
    void SetVehicleThumbnail(int32 Index, UTexture* Thumbnail);

    /** 设置某个地图条目的预览缩略图（悬停弹窗大图复用同一份） */
    void SetMapThumbnail(int32 Index, UTexture* Thumbnail);

    /** 切换当前显示的类别页，不广播委托（页签下标契约见 Core/Types/ControlTypes.h） */
    void SetCategory(EControlCategory Category);

    /** 展开/收起面板（带滑动动画） */
    void ToggleMenu();

    /** 菜单是否处于展开状态（ESC 关闭逻辑用） */
    bool IsOpen() const { return bOpen; }

protected:
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

    // 行/页签委托入口：下标由委托携带，不再需要固定槽位函数
    UFUNCTION() void HandleEntryClicked(int32 Index);
    UFUNCTION() void HandleEntryHovered(int32 Index);
    UFUNCTION() void HandleEntryUnhovered();
    UFUNCTION() void HandleEntrySettings(int32 Index);
    UFUNCTION() void HandleEntryPayload(int32 Index);
    UFUNCTION() void HandleCharacterClicked(int32 Index);
    UFUNCTION() void HandleCharacterBackpack(int32 Index);
    UFUNCTION() void HandleCharHovered(int32 Index);
    UFUNCTION() void HandleCharUnhovered();
    UFUNCTION() void HandleVehicleClicked(int32 Index);
    UFUNCTION() void HandleVehicleHovered(int32 Index);
    UFUNCTION() void HandleVehicleUnhovered();
    UFUNCTION() void HandleMapClicked(int32 Index);
    UFUNCTION() void HandleMapHovered(int32 Index);
    UFUNCTION() void HandleMapUnhovered();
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
    /** 统一的人物选中入口：广播人物下标并收起面板 */
    void RequestPickCharacter(int32 Index);
    /** 统一的选中入口：无效下标直接忽略；点击当前选中机型也广播（切回无人机入口），同机型重复换装由 Switcher 侧忽略 */
    void RequestPick(int32 Index);
    /** 构建悬停预览弹窗（默认隐藏） */
    void MakeTooltipPanel();
    /** 显示第 Index 个机型的悬停预览弹窗 */
    void ShowTooltip(int32 Index);
    /** 显示第 Index 个地图条目的悬停弹窗（有预览截图时展示大图） */
    void ShowMapTooltip(int32 Index);
    /** 人物/车辆条目的悬停弹窗（大图来自对应预览截图，说明文案固定） */
    void ShowCharTooltip(int32 Index);
    void ShowVehicleTooltip(int32 Index);
    /** 悬停弹窗公共绘制：大图（可空，空则隐藏大图区）+ 标题 + 说明，按行定位后显示 */
    void ShowItemTooltip(UControlTargetEntryWidget* Row, UTexture* Image,
        const FString& Title, const FString& Desc);
    /** 隐藏悬停预览弹窗 */
    void HideTooltip();
    /** 统一的设置入口：广播机型下标 */
    void RequestSettings(int32 Index);

    UPROPERTY()
    UCanvasPanel* RootCanvas = nullptr;

    UPROPERTY()
    UCanvasPanelSlot* PanelSlot = nullptr;

    /** 类别页签（与 CategoryNames 一一对应） */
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

    /** 无人机条目容器（按类别切换可见性） */
    UPROPERTY()
    TObjectPtr<UVerticalBox> DroneListBox = nullptr;

    /** 人物条目容器（按类别切换可见性） */
    UPROPERTY()
    TObjectPtr<UVerticalBox> CharListBox = nullptr;

    /** 车辆条目容器（按类别切换可见性） */
    UPROPERTY()
    TObjectPtr<UVerticalBox> VehicleListBox = nullptr;

    /** 车辆类别占位提示（无车辆条目时显示；按类别切换可见性） */
    UPROPERTY()
    TObjectPtr<UTextBlock> VehicleHintLabel = nullptr;

    /** 地图条目容器（按类别切换可见性） */
    UPROPERTY()
    TObjectPtr<UVerticalBox> MapListBox = nullptr;

    /** 地图行（与 MapNames 一一对应） */
    UPROPERTY()
    TArray<TObjectPtr<UControlTargetEntryWidget>> MapRows;

    /** 地图条目显示名（与 MapRows 一一对应） */
    TArray<FString> MapNames;

    /** 与 MapRows 一一对应的地图预览截图（悬停弹窗大图复用） */
    UPROPERTY(Transient)
    TArray<TObjectPtr<UTexture>> MapTextures;

    /** 车辆行（与 VehicleNames 一一对应） */
    TArray<FString> VehicleNames;
    UPROPERTY()
    TArray<TObjectPtr<UControlTargetEntryWidget>> VehicleRows;

    /** 与 VehicleRows 一一对应的车辆预览截图（悬停弹窗大图复用） */
    UPROPERTY(Transient)
    TArray<TObjectPtr<UTexture>> VehicleTextures;

    /** 机型行（与 ModelNames / EntryInfos 一一对应） */
    UPROPERTY()
    TArray<TObjectPtr<UControlTargetEntryWidget>> EntryRows;

    /** 人物行（与 CharacterNames 一一对应） */
    UPROPERTY()
    TArray<TObjectPtr<UControlTargetEntryWidget>> CharRows;

    /** 与 CharRows 一一对应的人物预览截图（悬停弹窗大图复用） */
    UPROPERTY(Transient)
    TArray<TObjectPtr<UTexture>> CharTextures;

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

    /** 大图区整体容器（地图条目无缩略图时隐藏） */
    UPROPERTY()
    TObjectPtr<USizeBox> TooltipImageBox = nullptr;

    UPROPERTY()
    TObjectPtr<UTextBlock> TooltipNameLabel = nullptr;

    UPROPERTY()
    TObjectPtr<UTextBlock> TooltipDescLabel = nullptr;

    UPROPERTY()
    TObjectPtr<UVerticalBox> TooltipParamBox = nullptr;

    TArray<FString> ModelNames;
    /** 人物条目显示名（与 CharRows 一一对应） */
    TArray<FString> CharacterNames;
    int32 SelectedIndex = 0;
    /** 当前选中的类别页（0=无人机 1=人物 2=车辆占位） */
    int32 SelectedCategory = 0;
    /** 当前选中的人物条目（-1 为未选中） */
    int32 SelectedCharIndex = -1;
    /** 当前选中的车辆条目（-1 为未选中） */
    int32 SelectedVehicleIndex = -1;
    /** 当前所在的地图条目（-1 为未选中/未知） */
    int32 SelectedMapIndex = -1;
    bool bOpen = false;
    float CurrentX = 390.f;
    float TargetX = 390.f;
    float PanelWidth = 330.f;
};
