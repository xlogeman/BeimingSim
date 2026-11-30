#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "InventorySlotWidget.generated.h"

class UBorder;
class UButton;
class UImage;
class UTextBlock;

/**
 * 通用物品格控件（装备格与背包格共用）：按钮底 + 图标 + 右下角数量角标。
 * 点击通过带 SlotKey 的动态委托向上广播——装备格传 ECharacterEquipSlot 的
 * 整数值，背包格传背包下标，父面板用 SlotKind 区分语义。
 */
UCLASS()
class BEIMINGSIM_API UInventorySlotWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    enum class ESlotKind : uint8
    {
        Equip,
        Bag
    };

    DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnSlotClicked, int32, SlotKind, int32, SlotKey);

    FOnSlotClicked OnSlotClicked;

    /** 构建一个固定尺寸的空格子 */
    void SetupSlot(ESlotKind InKind, int32 InKey, const FString& TipText);

    /** 填入物品（图标 + 数量角标） */
    void SetItem(UTexture2D* Icon, int32 Count, const FString& ItemName);

    /** 清空格子 */
    void ClearItem();

protected:
    UFUNCTION() void HandleClicked();

private:
    UPROPERTY()
    TObjectPtr<UButton> SlotButton = nullptr;

    UPROPERTY()
    TObjectPtr<UBorder> SlotBorder = nullptr;

    UPROPERTY()
    TObjectPtr<UImage> IconImage = nullptr;

    UPROPERTY()
    TObjectPtr<UTextBlock> CountLabel = nullptr;

    ESlotKind SlotKind = ESlotKind::Equip;
    int32 SlotKey = INDEX_NONE;
};
