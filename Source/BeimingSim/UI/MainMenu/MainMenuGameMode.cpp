#include "MainMenuGameMode.h"
#include "UI/MainMenu/MainMenuPlayerController.h"
#include "UI/MainMenu/MainMenuWidget.h"
#include "Engine/World.h"

AMainMenuGameMode::AMainMenuGameMode(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    // 主菜单专用 PlayerController：仅光标可见，无 F9/方向键等游戏快捷键
    PlayerControllerClass = AMainMenuPlayerController::StaticClass();
    // 不生成默认 Pawn：主菜单用默认视口相机，避免无人机/角色相关逻辑介入
    DefaultPawnClass = nullptr;
}

void AMainMenuGameMode::BeginPlay()
{
    Super::BeginPlay();

    UE_LOG(LogTemp, Warning, TEXT("[MainMenu] GameMode BeginPlay, World=%s"), *GetWorld()->GetName());

    if (UMainMenuWidget* Menu = CreateWidget<UMainMenuWidget>(GetWorld(), UMainMenuWidget::StaticClass()))
    {
        Menu->BuildUI();
        Menu->AddToViewport(100);
        UE_LOG(LogTemp, Warning, TEXT("[MainMenu] Widget added to viewport"));
    }
    else
    {
        UE_LOG(LogTemp, Error, TEXT("[MainMenu] CreateWidget FAILED"));
    }
}
