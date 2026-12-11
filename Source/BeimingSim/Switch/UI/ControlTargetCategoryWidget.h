#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ControlTargetCategoryWidget.generated.h"

class UButton;
class UTextBlock;

/** 类别页签控件：通过带 Index 的动态委托广播，替代 OnCategory0/1/2 固定槽位。 */
UCLASS()
class BEIMINGSIM_API UControlTargetCategoryWidget : public UUserWidget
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
