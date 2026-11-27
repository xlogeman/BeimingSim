#include "BeimingSimPlayerController.h"
#include "Camera/FreeFlyCameraPawn.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "AirSimCameraDirector.h"
#include "PIPCamera.h"
// AirSim 多旋翼 Pawn：F9 退出时判断切回的是否为无人机，决定恢复哪种输入模式
#include "Vehicles/Multirotor/FlyingPawn.h"

ABeimingSimPlayerController::ABeimingSimPlayerController()
{
    bShowMouseCursor = true;
    bEnableClickEvents = true;
    bEnableMouseOverEvents = true;
}

void ABeimingSimPlayerController::SetupInputComponent()
{
    Super::SetupInputComponent();

    // F9：随时切换自由视角（Controller 级绑定，不依赖当前 possessed 的 Pawn）
    InputComponent->BindKey(EKeys::F9, IE_Pressed, this, &ThisClass::ToggleFreeFlyCamera);

    // 方向键：追拍视角方位（↑=前方 ↓=后方 ←=左侧 →=右侧），自由视角期间不响应。
    // 不用数字键 1-4：AirSim 自带用它们切换下方的小图窗口。
    InputComponent->BindKey(EKeys::Up, IE_Pressed, this, &ThisClass::SwitchChaseDirectionFront);
    InputComponent->BindKey(EKeys::Down, IE_Pressed, this, &ThisClass::SwitchChaseDirectionRear);
    InputComponent->BindKey(EKeys::Left, IE_Pressed, this, &ThisClass::SwitchChaseDirectionLeft);
    InputComponent->BindKey(EKeys::Right, IE_Pressed, this, &ThisClass::SwitchChaseDirectionRight);
}

void ABeimingSimPlayerController::SwitchChaseDirection(int Direction)
{
    if (bFreeFlyActive)
    {
        return;
    }

    bool bSwitched = false;
    for (TActorIterator<AAirSimCameraDirector> It(GetWorld()); It; ++It)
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

void ABeimingSimPlayerController::ToggleFreeFlyCamera()
{
    if (!bFreeFlyActive)
    {
        // 记录进入前 CameraDirector 的视图模式（如飞机后方的 SpringArmChase 追拍），
        // 按 F9 退出时原样恢复，而不是固定切到机身 FPV。
        bSavedDirectorModeValid = false;
        for (TActorIterator<AAirSimCameraDirector> It(GetWorld()); It; ++It)
        {
            SavedDirectorMode = It->getMode();
            bSavedDirectorModeValid = true;
            break;
        }

        // 出生点用"当前屏幕上实际渲染的相机"位置：追拍视角下即飞机后方的相机处，
        // 自由视角从相机所在位置无缝开始，而不是跳到机身里。
        FVector SpawnLoc = FVector::ZeroVector;
        FRotator SpawnRot = FRotator::ZeroRotator;
        GetPlayerViewPoint(SpawnLoc, SpawnRot);

        APawn* CurrentPawn = GetPawn();
        if (SpawnLoc.IsNearlyZero())
        {
            SpawnLoc = CurrentPawn ? CurrentPawn->GetActorLocation() : GetFocalLocation();
            SpawnRot = CurrentPawn ? CurrentPawn->GetActorRotation() : GetControlRotation();
        }

        if (!IsValid(FreeFlyPawn))
        {
            FActorSpawnParameters Params;
            Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            Params.ObjectFlags |= RF_Transient;
            FreeFlyPawn = GetWorld()->SpawnActor<AFreeFlyCameraPawn>(
                AFreeFlyCameraPawn::StaticClass(), SpawnLoc, SpawnRot, Params);
        }
        if (!FreeFlyPawn)
        {
            UE_LOG(LogTemp, Warning, TEXT("FreeFlyCamera: 生成自由飞行相机失败"));
            return;
        }

        FreeFlyPawn->SetActorLocationAndRotation(SpawnLoc, SpawnRot);
        // Pawn 会被复用，必须重置内部 ViewRotation，
        // 否则按住右键转动时会跳回上一次自由视角的旧朝向。
        FreeFlyPawn->ResetView(SpawnRot);
        SavedVehiclePawn = CurrentPawn;

        Possess(FreeFlyPawn);
        SetViewTarget(FreeFlyPawn);
        SetControlRotation(SpawnRot);

        // 空闲态：光标可见、仅右键按下时捕获；按住右键期间由 SetLookActive 切 GameOnly。
        ApplyFreeFlyIdleInputMode();

        bFreeFlyActive = true;
        UE_LOG(LogTemp, Log, TEXT("FreeFlyCamera: 已切换到自由视角（F9 切回载具）"));
    }
    else
    {
        // 切回载具。先判定切回对象类别：无人机走相机导演恢复原视图模式；
        // 人物直接 SetViewTarget 回人物自身相机（SpringArm 跟随，即人物身后），
        // "从哪切的回哪去"，不能把人物视角恢复成无人机相机的追拍/FPV
        const bool bReturnToDrone = IsValid(SavedVehiclePawn) && Cast<AFlyingPawn>(SavedVehiclePawn) != nullptr;
        if (IsValid(SavedVehiclePawn))
        {
            Possess(SavedVehiclePawn);

            if (bReturnToDrone)
            {
                // 恢复进入自由视角前的视图模式（如飞机后方的 SpringArmChase 追拍视角）。
                // inputEventXxxView 内部会 setMode + showToScreen（SetViewTarget 到对应相机）。
                // 仅当找不到 Director 或没有记录时，才退回载具默认相机。
                bool bRestored = false;
                for (TActorIterator<AAirSimCameraDirector> It(GetWorld()); It; ++It)
                {
                    if (bSavedDirectorModeValid)
                    {
                        RestoreCameraDirectorView(*It);
                        bRestored = true;
                    }
                    else
                    {
                        APIPCamera* FpvCam = It->getFpvCamera();
                        if (FpvCam && FpvCam->IsAttachedTo(SavedVehiclePawn))
                        {
                            It->inputEventFpvView();
                            bRestored = true;
                        }
                    }
                    break;
                }
                if (!bRestored)
                {
                    SetViewTarget(SavedVehiclePawn);
                }
            }
            else
            {
                SetViewTarget(SavedVehiclePawn);
            }
        }

        // 恢复输入态：无人机恢复载具空闲态；人物恢复其对应的操控输入模式
        SavedVehiclePawn = nullptr;
        bFreeFlyActive = false;
        bSavedDirectorModeValid = false;

        if (bReturnToDrone)
        {
            ApplyVehicleIdleInputMode();
        }
        else
        {
            ApplyCharacterControlInputMode();
        }
        UE_LOG(LogTemp, Log, TEXT("FreeFlyCamera: 已切回载具视角"));
    }
}

void ABeimingSimPlayerController::RestoreCameraDirectorView(AAirSimCameraDirector* Director)
{
    switch (SavedDirectorMode)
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

void ABeimingSimPlayerController::ApplyFreeFlyIdleInputMode()
{
    // GameAndUI 清除 GameOnly 遗留的高精度/锁定/捕获状态并显示光标；
    // 不能用 NoCapture——无捕获时引擎不把鼠标按下事件下发给游戏输入，
    // 右键就永远触发不了 Pawn 的 BindKey 回调，故改为"仅右键按下时捕获"。
    SetInputMode(FInputModeGameAndUI());
    bShowMouseCursor = true;
    if (UGameViewportClient* GameViewport = GetWorld()->GetGameViewport())
    {
        GameViewport->SetMouseCaptureMode(EMouseCaptureMode::CaptureDuringRightMouseDown);
    }
}

void ABeimingSimPlayerController::CaptureDirectorViewMode()
{
    bSavedDirectorModeValid = false;
    for (TActorIterator<AAirSimCameraDirector> It(GetWorld()); It; ++It)
    {
        SavedDirectorMode = It->getMode();
        bSavedDirectorModeValid = true;
        break;
    }
}

void ABeimingSimPlayerController::RestoreDirectorViewMode()
{
    if (bSavedDirectorModeValid)
    {
        for (TActorIterator<AAirSimCameraDirector> It(GetWorld()); It; ++It)
        {
            // inputEventXxxView 内部会 setMode + showToScreen（SetViewTarget 到对应相机）
            RestoreCameraDirectorView(*It);
            break;
        }
    }
    else if (APawn* CurrentPawn = GetPawn())
    {
        SetViewTarget(CurrentPawn);
    }
    bSavedDirectorModeValid = false;
}

void ABeimingSimPlayerController::ApplyVehicleIdleInputMode()
{
    // 无人机操控默认态：光标可见（可点击 AirSim HUD 与自研面板），无鼠标捕获
    SetInputMode(FInputModeGameAndUI());
    bShowMouseCursor = true;
    if (UGameViewportClient* GameViewport = GetWorld()->GetGameViewport())
    {
        GameViewport->SetMouseCaptureMode(EMouseCaptureMode::NoCapture);
    }
}

void ABeimingSimPlayerController::ApplyCharacterControlInputMode()
{
    // 人物操控态：隐藏光标并持续捕获，保证 MouseX/MouseY 转视角流畅；
    // Tab 菜单打开时会临时切到 ApplyCharacterMenuInputMode
    SetInputMode(FInputModeGameOnly());
    bShowMouseCursor = false;
    if (UGameViewportClient* GameViewport = GetWorld()->GetGameViewport())
    {
        GameViewport->SetMouseCaptureMode(EMouseCaptureMode::CapturePermanently);
    }
}

void ABeimingSimPlayerController::ApplyCharacterMenuInputMode()
{
    // 人物态下打开 Tab 菜单：需要光标点击菜单条目，暂时取消捕获
    SetInputMode(FInputModeGameAndUI());
    bShowMouseCursor = true;
    if (UGameViewportClient* GameViewport = GetWorld()->GetGameViewport())
    {
        GameViewport->SetMouseCaptureMode(EMouseCaptureMode::NoCapture);
    }
}
