#include "ControlPossessionService.h"
#include "Core/BeimingSimPlayerController.h"
#include "Camera/Services/CameraViewService.h"
#include "Vehicles/Car/CarPawn.h"
#include "PIPCamera.h"

void FControlPossessionService::CaptureView(APlayerController* PC)
{
    if (auto* MyPC = Cast<ABeimingSimPlayerController>(PC))
    {
        MyPC->CaptureDirectorViewMode();
    }
}

void FControlPossessionService::ReleaseCarView(TObjectPtr<APIPCamera>& VehicleViewCamera)
{
    if (VehicleViewCamera)
    {
        VehicleViewCamera->disableMain();
        VehicleViewCamera = nullptr;
    }
}

void FControlPossessionService::PossessCharacter(APlayerController* PC, APawn* Target)
{
    ABeimingSimPlayerController* MyPC = Cast<ABeimingSimPlayerController>(PC);
    PC->Possess(Target);
    // 人物自带 SpringArm 相机组件（C++ 类）或蓝图相机，ViewTarget 指向 Pawn 即用其相机
    PC->SetViewTarget(Target);
    if (MyPC)
    {
        MyPC->ApplyCharacterControlInputMode();
    }
}

APIPCamera* FControlPossessionService::PossessVehicle(APlayerController* PC, ACarPawn* Car)
{
    ABeimingSimPlayerController* MyPC = Cast<ABeimingSimPlayerController>(PC);
    PC->Possess(Car);
    FCameraViewService::RestoreCarView(PC, Car);
    APIPCamera* VehicleViewCamera = FCameraViewService::FindCarViewCamera(Car);
    if (MyPC)
    {
        // 光标可见、可点面板，WASD 仍可操控车辆
        MyPC->ApplyVehicleIdleInputMode();
    }
    return VehicleViewCamera;
}

void FControlPossessionService::PossessDrone(APlayerController* PC, APawn* Drone)
{
    ABeimingSimPlayerController* MyPC = Cast<ABeimingSimPlayerController>(PC);
    PC->Possess(Drone);
    if (MyPC)
    {
        // 恢复切入人物前的视图模式（追拍/FPV 等），再恢复载具空闲输入态
        MyPC->RestoreDirectorViewMode();
        MyPC->ApplyVehicleIdleInputMode();
    }
    else
    {
        PC->SetViewTarget(Drone);
    }
}
