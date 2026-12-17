#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "MainMenuGameMode.generated.h"

/**
 * 主菜单专用 GameMode：仅用于 MainMenu 地图，不继承 AirSimGameMode，
 * 因此不会生成 SimHUD/SimMode，进入该地图即停留在主菜单界面，不启动仿真。
 * 仿真地图仍走全局默认的 BeimingSimGameMode，不受影响。
 */
UCLASS()
class BEIMINGSIM_API AMainMenuGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    AMainMenuGameMode(const FObjectInitializer& ObjectInitializer);

    /** BeginPlay 构建主菜单 UI 并加入视口 */
    virtual void BeginPlay() override;
};
