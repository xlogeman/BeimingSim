#pragma once

#include "CoreMinimal.h"
#include "CharacterInventoryTypes.generated.h"

/**
 * 人物装备部位。界面布局（DNF 风格）：
 * 左列自上而下 Head/Body/Hands/Weapon，右列 Legs/Feet/Accessory1/Accessory2，
 * 中间为角色预览。
 */
UENUM(BlueprintType)
enum class ECharacterEquipSlot : uint8
{
    Head        UMETA(DisplayName = "头部"),
    Body        UMETA(DisplayName = "上身"),
    Hands       UMETA(DisplayName = "手部"),
    Weapon      UMETA(DisplayName = "武器"),
    Legs        UMETA(DisplayName = "下身"),
    Feet        UMETA(DisplayName = "脚部"),
    Accessory1  UMETA(DisplayName = "饰品位1"),
    Accessory2  UMETA(DisplayName = "饰品位2"),
};

/** 一件物品的展示信息（外观/名字/数量/描述），装备与背包格共用 */
USTRUCT(BlueprintType)
struct FInventoryItemInfo
{
    GENERATED_BODY()

    /** 显示名 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory")
    FString Name;

    /** 图标（为空时格子显示占底色） */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory")
    TSoftObjectPtr<UTexture2D> Icon;

    /** 数量（装备类通常为 1，背包可堆叠物 >1；<=1 不显示角标） */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory")
    int32 Count = 1;

    /** 悬停描述（后续tooltip用，当前界面先留字段） */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory")
    FText Description;
};
