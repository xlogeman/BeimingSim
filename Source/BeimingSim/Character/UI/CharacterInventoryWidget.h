#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Character/Types/CharacterInventoryTypes.h"
#include "CharacterInventoryWidget.generated.h"

class UBorder;
class UButton;
class UCanvasPanel;
class UImage;
class UInventorySlotWidget;
class USizeBox;
class UTextBlock;
class UTexture;
class UUniformGridPanel;
class UVerticalBox;

/**
 * 人物背包/装备面板（DNF 风格，纯 C++ 构建 UMG）：
 * 居中大面板 = 顶部标题行（角色名 + 关闭按钮）
 *   左列 4 个装备格（头/上身/手部/武器）+ 中间角色预览 + 右列 4 个装备格
 *   （下身/脚部/饰品位1/饰品位2）+ 分隔后右侧背包格阵列（5 列 x 4 行）。
 * 点半透明遮罩或关闭按钮关闭。
 *
 * 接口阶段：SetEquipItem/SetBagItem 仅更新格子显示（图标/数量/名字），
 * 装备点击、背包点击、关闭均以动态委托向上广播，由外部（Switcher 或未来的
 * InventoryService）决定实际穿脱/移动逻辑。
 */
UCLASS()
class BEIMINGSIM_API UCharacterInventoryWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnEquipSlotClicked, ECharacterEquipSlot, SlotType);
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnBagSlotClicked, int32, BagIndex);
    DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnCloseRequested);

    /** 点击某装备格（当前装备被点，通常意味着卸下/换装意图） */
    FOnEquipSlotClicked OnEquipSlotClicked;

    /** 点击某背包格 */
    FOnBagSlotClicked OnBagSlotClicked;

    /** 请求关闭面板（关闭按钮/遮罩点击） */
    FOnCloseRequested OnCloseRequested;

    /** 背包格数量（5 列 x 4 行） */
    static constexpr int32 BagSlotCount = 20;
    static constexpr int32 BagColumns = 5;

    /** 构建界面；需在 AddToViewport 之前调用一次 */
    void BuildPanel();

    /** 打开面板并显示指定角色的名字与预览图（预览图可为空，显示占位） */
    void OpenPanel(const FString& InCharacterName, UTexture* Preview);

    /** 关闭并从视口移除 */
    void ClosePanel();

    bool IsPanelOpen() const;

    /** 装备格填充/清空（接口阶段只改显示） */
    void SetEquipItem(ECharacterEquipSlot SlotType, const FInventoryItemInfo& Item);
    void ClearEquipItem(ECharacterEquipSlot SlotType);

    /** 背包格填充/清空（BagIndex 越界忽略；接口阶段只改显示） */
    void SetBagItem(int32 BagIndex, const FInventoryItemInfo& Item);
    void ClearBagItem(int32 BagIndex);

    UFUNCTION() void HandleSlotClicked(int32 SlotKind, int32 SlotKey);
    UFUNCTION() void HandleCloseClicked();

private:
    UInventorySlotWidget* FindEquipSlot(ECharacterEquipSlot SlotType) const;
    UInventorySlotWidget* FindBagSlot(int32 BagIndex) const;

    UPROPERTY()
    UCanvasPanel* RootCanvas = nullptr;

    /** 半透明遮罩（点击关闭） */
    UPROPERTY()
    TObjectPtr<UBorder> DimBorder = nullptr;

    UPROPERTY()
    TObjectPtr<UBorder> PanelBorder = nullptr;

    UPROPERTY()
    TObjectPtr<UTextBlock> TitleLabel = nullptr;

    /** 角色预览图（缩略图 RT，可为空） */
    UPROPERTY()
    TObjectPtr<UImage> PreviewImage = nullptr;

    /** 预览图外框尺寸盒（OpenPanel 按纹理宽高比重设宽高） */
    UPROPERTY()
    TObjectPtr<USizeBox> PreviewBox = nullptr;

    /** 角色名小字（预览图下方） */
    UPROPERTY()
    TObjectPtr<UTextBlock> PreviewNameLabel = nullptr;

    /** 与 ECharacterEquipSlot 一一对应（按枚举值索引） */
    UPROPERTY()
    TArray<TObjectPtr<UInventorySlotWidget>> EquipSlots;

    UPROPERTY()
    TObjectPtr<UUniformGridPanel> BagGrid = nullptr;

    /** 与背包下标一一对应 */
    UPROPERTY()
    TArray<TObjectPtr<UInventorySlotWidget>> BagSlots;

    FString CharacterName;
    bool bOpen = false;
};
