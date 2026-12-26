#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ControlTargetEntryData.h"
#include "ControlTargetEntryWidget.generated.h"

class UButton;
class UImage;
class UTextBlock;
class UTexture;

/**
 * 菜单条目的独立控件：自己持有按钮、缩略图、名称与行尾"设置"按钮，
 * 通过带 Index 的委托向上广播，父面板不再需要固定槽位 UFUNCTION。
 */
UCLASS()
class BEIMINGSIM_API UControlTargetEntryWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    // 父列表绑定时附加类别，跨页签的延迟回调不会误选同下标条目。
    DECLARE_MULTICAST_DELEGATE_OneParam(FOnTargetRow, int32);
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDroneEntrySettings, int32, Index);
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDroneEntryPayload, int32, Index);
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDroneEntryBackpack, int32, Index);
    DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnDroneEntryUnhovered);

    FOnTargetRow OnEntryClicked;
    FOnTargetRow OnEntryHovered;
    FOnDroneEntrySettings OnEntrySettings;
    FOnDroneEntryPayload OnEntryPayload;
    FOnDroneEntryBackpack OnEntryBackpack;
    FOnDroneEntryUnhovered OnEntryUnhovered;

    /** 构建一行；bShowSettings=true 显示行尾齿轮按钮（机型行），
     *  bShowBackpack=true 显示行尾背包按钮（人物行），
     *  bShowPayload=true 显示行尾挂载按钮（机型行，打开外设挂载面板），
     *  三者可并存互不干扰 */
    void SetupEntry(int32 InIndex, FControlTargetEntryData InData, bool bInShowSettings,
        bool bInShowBackpack = false, bool bInShowPayload = false);

    const FControlTargetEntryData& GetData() const { return Data; }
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
    UPROPERTY(Transient)
    FControlTargetEntryData Data;
    void SetThumbnail(UTexture* InThumbnail);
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
