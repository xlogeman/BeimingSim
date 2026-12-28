#pragma once

#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "SimToolbarWidget.generated.h"

UCLASS()
class USimToolbarWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    void Build();
    void SetShown(bool bShown);
    UButton* AddAction(const FString& Label, const FString& Key, const FString& Icon,
        EHorizontalAlignment Side = HAlign_Right);

private:
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
    float RevealProgress = 1.f;
    bool bTargetShown = true;

    UPROPERTY(Transient)
    TObjectPtr<class UHorizontalBox> Row;
};
