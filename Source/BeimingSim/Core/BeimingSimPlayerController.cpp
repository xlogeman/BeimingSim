#include "BeimingSimPlayerController.h"
#include "BeimingInputModeHelper.h"
#include "Camera/FreeFlyCameraPawn.h"
#include "Camera/Services/CameraViewService.h"
#include "Camera/PiP/CameraPiPManager.h"
#include "Config/SimConfigManager.h"
#include "Core/ActorQuery.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Switch/ControlTargetSwitcher.h"
#include "UI/MainMenu/MainMenuWidget.h"
#include "AirSimCameraDirector.h"
#include "PIPCamera.h"
// AirSim 多旋翼 Pawn：F9 退出时判断切回的是否为无人机，决定恢复哪种输入模式
#include "Vehicles/Multirotor/FlyingPawn.h"
// BEIMING patch: 混合载具 —— AirSim PhysXCar 车，F9 返回时恢复车内视角
#include "Vehicles/Car/CarPawn.h"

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

    // Alt：按住时临时显示光标（左右 Alt 均可），松开恢复；模式切换时覆盖会被清除
    InputComponent->BindKey(EKeys::LeftAlt, IE_Pressed, this, &ThisClass::HandleAltPressed);
    InputComponent->BindKey(EKeys::LeftAlt, IE_Released, this, &ThisClass::HandleAltReleased);
    InputComponent->BindKey(EKeys::RightAlt, IE_Pressed, this, &ThisClass::HandleAltPressed);
    InputComponent->BindKey(EKeys::RightAlt, IE_Released, this, &ThisClass::HandleAltReleased);

    // ESC：呼出/收起主菜单覆盖层（与配置面板、Tab 菜单、PiP 菜单的 ESC 绑定并存，
    // 由 HandleEscapePressed 内部协调：有面板开着时让给各自的收起绑定）
    InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &ThisClass::HandleEscapePressed);
}

void ABeimingSimPlayerController::HandleEscapePressed()
{
    // 其它面板/菜单开着时 ESC 归它们（各自的 ESC 绑定负责收起），不弹主菜单
    const ASimConfigManager* ConfigManager = BeimingQuery::FindFirstActor<ASimConfigManager>(GetWorld());
    if (ConfigManager && ConfigManager->IsAnyPanelOpen())
    {
        return;
    }
    const AControlTargetSwitcher* Switcher = BeimingQuery::FindFirstActor<AControlTargetSwitcher>(GetWorld());
    if (Switcher && Switcher->IsMenuOpen())
    {
        return;
    }
    const ACameraPiPManager* PiPManager = BeimingQuery::FindFirstActor<ACameraPiPManager>(GetWorld());
    if (PiPManager && PiPManager->IsCameraMenuOpen())
    {
        return;
    }

    ToggleMainMenuOverlay();
}

void ABeimingSimPlayerController::ToggleMainMenuOverlay()
{
    if (!IsValid(MainMenuOverlay))
    {
        MainMenuOverlay = CreateWidget<UMainMenuWidget>(this, UMainMenuWidget::StaticClass());
        if (!MainMenuOverlay)
        {
            return;
        }
        // 纯 C++ 建树必须在 AddToViewport 之前（同 MainMenuGameMode 的约束）
        MainMenuOverlay->BuildUI();
        // 覆盖层模式："进入仿真"按钮变为"返回菜单"（切回主菜单地图）
        MainMenuOverlay->SetOverlayMode();
        MainMenuOverlay->AddToViewport(200);
        MainMenuOverlay->SetVisibility(ESlateVisibility::Hidden);
    }

    if (!MainMenuOverlay->IsOverlayShownOrFading())
    {
        // 呼出：带 0.1s 渐显；菜单需要鼠标点击，GameAndUI 且强制显示光标（与载具空闲态一致）
        FInputModeGameAndUI Mode;
        Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        SetInputMode(Mode);
        bShowMouseCursor = true;
        MainMenuOverlay->ShowOverlay();
    }
    else
    {
        // 收起：带 0.1s 渐隐；输入模式立即恢复（按当前操控对象，同 F9 切回载具的判定）
        MainMenuOverlay->HideOverlay();
        if (bFreeFlyActive)
        {
            ApplyFreeFlyIdleInputMode();
        }
        else if (Cast<AFlyingPawn>(GetPawn()) || Cast<ACarPawn>(GetPawn()))
        {
            ApplyVehicleIdleInputMode();
        }
        else if (GetPawn())
        {
            ApplyCharacterControlInputMode();
        }
    }
}

void ABeimingSimPlayerController::SwitchChaseDirection(int Direction)
{
    // 只有在操控无人机时方向键才切换追拍视角；自由视角/驾驶车/操控人物时不响应，
    // 避免与车辆的方向键油门/转向绑定同时生效
    if (bFreeFlyActive || Cast<AFlyingPawn>(GetPawn()) == nullptr)
    {
        return;
    }
    FBeimingInputModeHelper::SwitchChaseDirection(GetWorld(), Direction);
}

void ABeimingSimPlayerController::ToggleFreeFlyCamera()
{
    if (!bFreeFlyActive)
    {
        // 记录进入前 CameraDirector 的视图模式（如飞机后方的 SpringArmChase 追拍），
        // 按 F9 退出时原样恢复，而不是固定切到机身 FPV。
        CaptureDirectorViewMode();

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
        // 车辆恢复其车载相机视角（与切进车辆时的选择一致）；人物直接
        // SetViewTarget 回人物自身相机（SpringArm 跟随，即人物身后），
        // "从哪切的回哪去"，不能把人物视角恢复成无人机相机的追拍/FPV
        ACarPawn* SavedCarPawn = IsValid(SavedVehiclePawn) ? Cast<ACarPawn>(SavedVehiclePawn) : nullptr;
        const bool bReturnToDrone = IsValid(SavedVehiclePawn) && !SavedCarPawn
            && Cast<AFlyingPawn>(SavedVehiclePawn) != nullptr;
        if (IsValid(SavedVehiclePawn))
        {
            Possess(SavedVehiclePawn);

            if (SavedCarPawn)
            {
                // BEIMING patch: 混合载具 —— 恢复车视角（第三人称追尾优先，回退驾驶位/前中/后中）。
                // 回退链在 FCameraViewService（与 Tab 切上车共用同一份）
                FCameraViewService::RestoreCarView(this, SavedCarPawn);
            }
            else if (bReturnToDrone)
            {
                // 恢复进入自由视角前的视图模式（如飞机后方的 SpringArmChase 追拍视角）。
                // inputEventXxxView 内部会 setMode + showToScreen（SetViewTarget 到对应相机）。
                // 仅当找不到 Director 或没有记录时，才退回载具默认相机。
                bool bRestored = false;
                if (AAirSimCameraDirector* Director = BeimingQuery::FindFirstActor<AAirSimCameraDirector>(GetWorld()))
                {
                    if (bSavedDirectorModeValid)
                    {
                        FBeimingInputModeHelper::RestoreCameraDirectorView(Director, SavedDirectorMode);
                        bRestored = true;
                    }
                    else
                    {
                        APIPCamera* FpvCam = Director->getFpvCamera();
                        if (FpvCam && FpvCam->IsAttachedTo(SavedVehiclePawn))
                        {
                            Director->inputEventFpvView();
                            bRestored = true;
                        }
                    }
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

        // 恢复输入态：无人机/车辆恢复载具空闲态；人物恢复其对应的操控输入模式
        SavedVehiclePawn = nullptr;
        bFreeFlyActive = false;
        bSavedDirectorModeValid = false;

        if (bReturnToDrone || SavedCarPawn)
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

void ABeimingSimPlayerController::CaptureDirectorViewMode()
{
    FBeimingInputModeHelper::CaptureDirectorViewMode(this, SavedDirectorMode, bSavedDirectorModeValid);
}

void ABeimingSimPlayerController::RestoreDirectorViewMode()
{
    FBeimingInputModeHelper::RestoreDirectorViewMode(this, SavedDirectorMode, bSavedDirectorModeValid);
}

void ABeimingSimPlayerController::HandleAltPressed()
{
    bAltHeld = true;

    // 仅在光标当前不可见（人物操控等 GameOnly 态）时接管；
    // GameAndUI 态光标本就可见，交给引擎点击捕获机制管理，不干预
    if (!bShowMouseCursor)
    {
        bAltForcedShow = true;
        bShowMouseCursor = true;
    }
}

void ABeimingSimPlayerController::HandleAltReleased()
{
    bAltHeld = false;

    if (bAltForcedShow)
    {
        bAltForcedShow = false;
        bShowMouseCursor = false;
    }
}

void ABeimingSimPlayerController::ApplyVehicleIdleInputMode()
{
    bAltForcedShow = false;
    FBeimingInputModeHelper::ApplyVehicleIdle(this);
}

void ABeimingSimPlayerController::ApplyCharacterControlInputMode()
{
    bAltForcedShow = false;
    FBeimingInputModeHelper::ApplyCharacterControl(this);
}

void ABeimingSimPlayerController::ApplyCharacterMenuInputMode()
{
    bAltForcedShow = false;
    FBeimingInputModeHelper::ApplyCharacterMenu(this);
}

void ABeimingSimPlayerController::ApplyFreeFlyIdleInputMode()
{
    bAltForcedShow = false;
    FBeimingInputModeHelper::ApplyFreeFlyIdle(this);
}
