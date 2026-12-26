#pragma once

#include "CoreMinimal.h"

class APlayerController;
class APawn;
class ACarPawn;
class APIPCamera;

// 调用方负责目标发现、生成和菜单状态，服务只处理本地接管、相机与输入。
struct FControlPossessionService
{
    static void CaptureView(APlayerController* PC);
    static void ReleaseCarView(TObjectPtr<APIPCamera>& VehicleViewCamera);
    static void PossessCharacter(APlayerController* PC, APawn* Target);
    static APIPCamera* PossessVehicle(APlayerController* PC, ACarPawn* Car);
    static void PossessDrone(APlayerController* PC, APawn* Drone);
};
