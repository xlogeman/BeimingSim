#pragma once

#include "CoreMinimal.h"
#include "AirSimCameraDirector.h"

class APlayerController;
class UWorld;

/**
 * 输入模式与 AirSim CameraDirector 视图辅助。
 * Controller 的 ApplyXxx 公开方法保持原样，只把实现集中到这里，
 * 供 Controller 与自由相机/操控目标切换器共用同一套约定。
 */
class FBeimingInputModeHelper
{
public:
    static void ApplyVehicleIdle(APlayerController* PC);
    static void ApplyCharacterControl(APlayerController* PC);
    static void ApplyCharacterMenu(APlayerController* PC);
    static void ApplyFreeFlyIdle(APlayerController* PC);

    static void CaptureDirectorViewMode(APlayerController* PC,
        ECameraDirectorMode& OutMode, bool& bOutValid);
    static void RestoreDirectorViewMode(APlayerController* PC,
        ECameraDirectorMode Mode, bool& bInOutValid);
    static void RestoreCameraDirectorView(AAirSimCameraDirector* Director, ECameraDirectorMode Mode);

    /** 追拍方位切换；自由视角期间由调用方先拦截 */
    static void SwitchChaseDirection(UWorld* World, int32 Direction);
};
