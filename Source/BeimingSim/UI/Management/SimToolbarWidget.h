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
    UButton* AddAction(const FString& Label, const FString& Key, const FString& Icon,
        EHorizontalAlignment Side = HAlign_Right);

private:
    UPROPERTY(Transient)
    TObjectPtr<class UHorizontalBox> Row;
};
