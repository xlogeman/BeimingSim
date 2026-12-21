#include "MainMenuGameMode.h"
#include "UI/MainMenu/MainMenuPlayerController.h"
#include "UI/MainMenu/MainMenuWidget.h"
#include "CineCameraActor.h"
#include "CineCameraComponent.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

AMainMenuGameMode::AMainMenuGameMode(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    // 主菜单专用 PlayerController：仅光标可见，无 F9/方向键等游戏快捷键
    PlayerControllerClass = AMainMenuPlayerController::StaticClass();
    // 不生成默认 Pawn：视角由场景中的电影摄像机 Actor 提供（SetViewTarget）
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

    // 视角交给场景中的电影摄像机作为背景画面；
    // 优先取打了 "MainMenuBg" Tag 的机位，否则取场景里第一台电影摄像机
    if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
    {
        ACineCameraActor* Camera = nullptr;
        for (TActorIterator<ACineCameraActor> It(GetWorld()); It; ++It)
        {
            if (!Camera || It->ActorHasTag(TEXT("MainMenuBg")))
            {
                Camera = *It;
                if (Camera->ActorHasTag(TEXT("MainMenuBg")))
                {
                    break;
                }
            }
        }
        if (Camera)
        {
            // 电影摄像机默认按片门比例锁定宽高比（如 1.85:1，比窗口的 16:9 更宽），
            // 画面会上下留黑边；作为主菜单背景直接跟随窗口宽高比，关闭约束
            Camera->GetCineCameraComponent()->bConstrainAspectRatio = false;

            PC->SetViewTarget(Camera);
            UE_LOG(LogTemp, Warning, TEXT("[MainMenu] ViewTarget -> CineCamera %s"), *Camera->GetName());
        }
        else
        {
            UE_LOG(LogTemp, Warning, TEXT("[MainMenu] No CineCameraActor found in MainMenu map"));
        }
    }
}
