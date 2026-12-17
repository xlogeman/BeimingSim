#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "MainMenuPlayerController.generated.h"

/**
 * 主菜单专用 PlayerController：仅显示光标，不绑定任何游戏快捷键，
 * 避免复用 ABeimingSimPlayerController 时 F9/方向键等在主菜单误触发。
 */
UCLASS()
class BEIMINGSIM_API AMainMenuPlayerController : public APlayerController
{
    GENERATED_BODY()

public:
    AMainMenuPlayerController();
};
