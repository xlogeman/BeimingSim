#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "CameraPiPEntryWidget.generated.h"

class UButton;
class UTextBlock;

/**
 * 画中画镜头列表的单行条目（与 ControlTargetEntryWidget 同一模式：
 * 独立 UUserWidget + 带 Index 的动态委托向上广播，条目数量无上限）。
 */
UCLASS()
class BEIMINGSIM_API UCameraPiPEntryWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPiPEntryClicked, int32, Index);
    FOnPiPEntryClicked OnEntryClicked;

    /** 构建条目；InIndex 为列表下标，原样随委托广播 */
    void SetupEntry(int32 InIndex, const FString& InLabel);

private:
    UFUNCTION()
    void HandleClicked();

    UPROPERTY()
    TObjectPtr<UButton> EntryButton = nullptr;

    UPROPERTY()
    TObjectPtr<UTextBlock> NameLabel = nullptr;

    int32 EntryIndex = INDEX_NONE;
};
