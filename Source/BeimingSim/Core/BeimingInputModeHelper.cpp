#include "BeimingInputModeHelper.h"

#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "AirSimCameraDirector.h"
#include "PIPCamera.h"

void FBeimingInputModeHelper::ApplyVehicleIdle(APlayerController* PC)
{
    if (!PC)
    {
        return;
    }
    // 无人机操控默认态：光标可见（可点击 AirSim HUD 与自研面板），无鼠标捕获
    PC->SetInputMode(FInputModeGameAndUI());
    PC->bShowMouseCursor = true;
    if (UGameViewportClient* GameViewport = PC->GetWorld()->GetGameViewport())
    {
        GameViewport->SetMouseCaptureMode(EMouseCaptureMode::NoCapture);
    }
}

void FBeimingInputModeHelper::ApplyCharacterControl(APlayerController* PC)
{
    if (!PC)
    {
        return;
    }
    // 人物操控态：隐藏光标并持续捕获，保证 MouseX/MouseY 转视角流畅；
    // Tab 菜单打开时会临时切到 ApplyCharacterMenu
    PC->SetInputMode(FInputModeGameOnly());
    PC->bShowMouseCursor = false;
    if (UGameViewportClient* GameViewport = PC->GetWorld()->GetGameViewport())
    {
        GameViewport->SetMouseCaptureMode(EMouseCaptureMode::CapturePermanently);
    }
    UE_LOG(LogTemp, Log, TEXT("[AtkTrace] ApplyCharacterControl: 已进入人物操控输入态（GameOnly + CapturePermanently）"));
}

void FBeimingInputModeHelper::ApplyCharacterMenu(APlayerController* PC)
{
    if (!PC)
    {
        return;
    }
    // 人物态下打开 Tab 菜单：需要光标点击菜单条目，暂时取消捕获
    PC->SetInputMode(FInputModeGameAndUI());
    PC->bShowMouseCursor = true;
    if (UGameViewportClient* GameViewport = PC->GetWorld()->GetGameViewport())
    {
        GameViewport->SetMouseCaptureMode(EMouseCaptureMode::NoCapture);
    }
    UE_LOG(LogTemp, Log, TEXT("[AtkTrace] ApplyCharacterMenu: 已进入菜单输入态（GameAndUI + NoCapture，此时左键不会下发给游戏输入）"));
}

void FBeimingInputModeHelper::ApplyFreeFlyIdle(APlayerController* PC)
{
    if (!PC)
    {
        return;
    }
    // GameAndUI 清除 GameOnly 遗留的高精度/锁定/捕获状态并显示光标；
    // 不能用 NoCapture——无捕获时引擎不把鼠标按下事件下发给游戏输入，
    // 右键就永远触发不了 Pawn 的 BindKey 回调，故改为"仅右键按下时捕获"。
    PC->SetInputMode(FInputModeGameAndUI());
    PC->bShowMouseCursor = true;
    if (UGameViewportClient* GameViewport = PC->GetWorld()->GetGameViewport())
    {
        GameViewport->SetMouseCaptureMode(EMouseCaptureMode::CaptureDuringRightMouseDown);
    }
}

void FBeimingInputModeHelper::CaptureDirectorViewMode(APlayerController* PC,
    ECameraDirectorMode& OutMode, bool& bOutValid)
{
    bOutValid = false;
    if (!PC)
    {
        return;
    }
    for (TActorIterator<AAirSimCameraDirector> It(PC->GetWorld()); It; ++It)
    {
        OutMode = It->getMode();
        bOutValid = true;
        break;
    }
}

void FBeimingInputModeHelper::RestoreDirectorViewMode(APlayerController* PC,
    ECameraDirectorMode Mode, bool& bInOutValid)
{
    if (bInOutValid && PC)
    {
        for (TActorIterator<AAirSimCameraDirector> It(PC->GetWorld()); It; ++It)
        {
            // inputEventXxxView 内部会 setMode + showToScreen（SetViewTarget 到对应相机）
            RestoreCameraDirectorView(*It, Mode);
            break;
        }
    }
    else if (PC)
    {
        if (APawn* CurrentPawn = PC->GetPawn())
        {
            PC->SetViewTarget(CurrentPawn);
        }
    }
    bInOutValid = false;
}

void FBeimingInputModeHelper::RestoreCameraDirectorView(AAirSimCameraDirector* Director, ECameraDirectorMode Mode)
{
    if (!Director)
    {
        return;
    }
    switch (Mode)
    {
    case ECameraDirectorMode::CAMERA_DIRECTOR_MODE_FPV:              Director->inputEventFpvView(); break;
    case ECameraDirectorMode::CAMERA_DIRECTOR_MODE_GROUND_OBSERVER:  Director->inputEventGroundView(); break;
    case ECameraDirectorMode::CAMERA_DIRECTOR_MODE_FLY_WITH_ME:      Director->inputEventFlyWithView(); break;
    case ECameraDirectorMode::CAMERA_DIRECTOR_MODE_MANUAL:           Director->inputEventManualView(); break;
    case ECameraDirectorMode::CAMERA_DIRECTOR_MODE_SPRINGARM_CHASE:  Director->inputEventSpringArmChaseView(); break;
    case ECameraDirectorMode::CAMERA_DIRECTOR_MODE_BACKUP:           Director->inputEventBackupView(); break;
    case ECameraDirectorMode::CAMERA_DIRECTOR_MODE_NODISPLAY:        Director->inputEventNoDisplayView(); break;
    case ECameraDirectorMode::CAMERA_DIRECTOR_MODE_FRONT:            Director->inputEventFrontView(); break;
    }
}

void FBeimingInputModeHelper::SwitchChaseDirection(UWorld* World, int32 Direction)
{
    if (!World)
    {
        return;
    }
    bool bSwitched = false;
    for (TActorIterator<AAirSimCameraDirector> It(World); It; ++It)
    {
        // 手动相机模式（M 键）下方向键被 ManualPoseController 占用（移动相机），不切换追拍方位
        if (It->getMode() == ECameraDirectorMode::CAMERA_DIRECTOR_MODE_MANUAL)
        {
            return;
        }
        It->inputEventChaseDirection(Direction);
        bSwitched = true;
        break;
    }
    if (!bSwitched)
    {
        UE_LOG(LogTemp, Warning, TEXT("SwitchChaseDirection: 场景中未找到 AirSimCameraDirector"));
    }
}
