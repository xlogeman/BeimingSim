#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ControlTargetTooltipWidget.generated.h"

class UTextBlock;
struct FControlTargetEntryData;

UCLASS()
class UControlTargetTooltipWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    void Build();
    void Present(const FControlTargetEntryData& Entry, const FString& Fallback, bool bKeepImageSpace);

private:
    UTextBlock* MakeLabel(const FString& Text, int32 FontSize, FLinearColor Color) const;
    UPROPERTY(Transient)
    TObjectPtr<class UImage> TooltipImage;
    UPROPERTY(Transient)
    TObjectPtr<class USizeBox> TooltipImageBox;
    UPROPERTY(Transient)
    TObjectPtr<class UTextBlock> TooltipNameLabel;
    UPROPERTY(Transient)
    TObjectPtr<class UTextBlock> TooltipDescLabel;
    UPROPERTY(Transient)
    TObjectPtr<class UVerticalBox> TooltipParamBox;
};
