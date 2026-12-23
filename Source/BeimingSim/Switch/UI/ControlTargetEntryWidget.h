#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ControlTargetEntryWidget.generated.h"

class UButton;
class UImage;
class UTextBlock;
class UTexture;

/**
 * 机型/人物行的独立控件：自己持有按钮、缩略图、名称与行尾"设置"按钮，
 * 通过带 Index 的动态委托向上广播，父面板不再需要固定槽位 UFUNCTION。
 */
UCLASS()
class BEIMINGSIM_API UControlTargetEntryWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDroneEntryClicked, int32, Index);
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDroneEntryHovered, int32, Index);
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDroneEntrySettings, int32, Index);
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDroneEntryPayload, int32, Index);
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDroneEntryBackpack, int32, Index);
    DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnDroneEntryUnhovered);

    FOnDroneEntryClicked OnEntryClicked;
    FOnDroneEntryHovered OnEntryHovered;
    FOnDroneEntrySettings OnEntrySettings;
    FOnDroneEntryPayload OnEntryPayload;
    FOnDroneEntryBackpack OnEntryBackpack;
    FOnDroneEntryUnhovered OnEntryUnhovered;

    /** 构建一行；bShowSettings=true 显示行尾齿轮按钮（机型行），
     *  bShowBackpack=true 显示行尾背包按钮（人物行），
     *  bShowPayload=true 显示行尾挂载按钮（机型行，打开外设挂载面板），
     *  三者可并存互不干扰 */
    void SetupEntry(int32 InIndex, const FString& InLabel, bool bInShowSettings,
        bool bInShowBackpack = false, bool bInShowPayload = false);

    void SetThumbnail(UTexture* InThumbnail);
    void SetSelected(bool bInSelected);

    /** Tooltip 定位需要读取行按钮的实际几何位置 */
    UButton* GetEntryButton() const;

protected:
    UFUNCTION() void HandleEntryClicked();
    UFUNCTION() void HandleEntryHovered();
    UFUNCTION() void HandleEntryUnhovered();
    UFUNCTION() void HandleSettingsClicked();
    UFUNCTION() void HandlePayloadClicked();
    UFUNCTION() void HandleBackpackClicked();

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

    UPROPERTY()
    TObjectPtr<UButton> PayloadButton = nullptr;

    UPROPERTY()
    TObjectPtr<UButton> BackpackButton = nullptr;

    int32 EntryIndex = INDEX_NONE;
    bool bSelected = false;
};
