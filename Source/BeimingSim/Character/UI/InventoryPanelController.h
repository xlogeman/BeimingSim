#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "InventoryPanelController.generated.h"

class UCharacterInventoryWidget;
class UTexture;

UCLASS()
class UInventoryPanelController : public UObject
{
    GENERATED_BODY()

public:
    void Open(UWorld* World, const FString& Name, UTexture* Preview);
    void Close();

private:
    UPROPERTY(Transient)
    TObjectPtr<UCharacterInventoryWidget> InventoryWidget;
};
