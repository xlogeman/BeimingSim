#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "DroneSwitchEntryWidget.generated.h"

class UButton;
class UImage;
class UTextBlock;
class UTexture;

/**
 * 机型/人物行的独立控件：自己持有按钮、缩略图、名称与行尾"设置"按钮，
 * 通过带 Index 的动态委托向上广播，父面板不再需要固定槽位 UFUNCTION。
 */
UCLASS()
class BEIMINGSIM_API UDroneSwitchEntryWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDroneEntryClicked, int32, Index);
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDroneEntryHovered, int32, Index);
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDroneEntrySettings, int32, Index);
    DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnDroneEntryUnhovered);

    FOnDroneEntryClicked OnEntryClicked;
    FOnDroneEntryHovered OnEntryHovered;
    FOnDroneEntrySettings OnEntrySettings;
    FOnDroneEntryUnhovered OnEntryUnhovered;

    /** 构建一行；bShowSettings=true 时显示行尾齿轮按钮（仅机型行） */
    void SetupEntry(int32 InIndex, const FString& InLabel, bool bInShowSettings);

    void SetThumbnail(UTexture* InThumbnail);
    void SetSelected(bool bInSelected);

    /** Tooltip 定位需要读取行按钮的实际几何位置 */
    UButton* GetEntryButton() const;

protected:
    UFUNCTION() void HandleEntryClicked();
    UFUNCTION() void HandleEntryHovered();
    UFUNCTION() void HandleEntryUnhovered();
    UFUNCTION() void HandleSettingsClicked();

private:
    void ApplyStyle();

    UPROPERTY()
    TObjectPtr<UButton> EntryButton = nullptr;

    UPROPERTY()
    TObjectPtr<UImage> ThumbImage = nullptr;

    UPROPERTY()
    TObjectPtr<UTextBlock> NameLabel = nullptr;

    UPROPERTY()
    TObjectPtr<UButton> SettingsButton = nullptr;

    int32 EntryIndex = INDEX_NONE;
    bool bSelected = false;
};

/**
 * 类别页签控件：同样通过带 Index 的委托广播，取消 OnCategory0/1/2 固定槽位。
 */
UCLASS()
class BEIMINGSIM_API UDroneSwitchCategoryWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDroneCategoryClicked, int32, Index);

    FOnDroneCategoryClicked OnCategoryClicked;

    void SetupCategory(int32 InIndex, const FString& InLabel);
    void SetSelected(bool bInSelected);

protected:
    UFUNCTION() void HandleClicked();

private:
    void ApplyStyle();

    UPROPERTY()
    TObjectPtr<UButton> TabButton = nullptr;

    int32 CategoryIndex = INDEX_NONE;
    bool bSelected = false;
};
