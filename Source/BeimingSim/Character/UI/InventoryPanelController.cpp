#include "InventoryPanelController.h"
#include "Character/UI/CharacterInventoryWidget.h"
#include "Engine/World.h"

void UInventoryPanelController::Open(UWorld* World, const FString& Name, UTexture* Preview)
{
    if (!InventoryWidget)
    {
        InventoryWidget = CreateWidget<UCharacterInventoryWidget>(World, UCharacterInventoryWidget::StaticClass());
    }
    if (!InventoryWidget)
    {
        UE_LOG(LogTemp, Warning, TEXT("ControlSwitcher: 人物装备/背包面板创建失败"));
        return;
    }
    InventoryWidget->OpenPanel(Name, Preview);
}

void UInventoryPanelController::Close()
{
    if (InventoryWidget && InventoryWidget->IsPanelOpen())
    {
        InventoryWidget->ClosePanel();
    }
}
