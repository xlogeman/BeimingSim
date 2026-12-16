#include "Camera/Services/CameraViewService.h"

#include "GameFramework/PlayerController.h"

// BEIMING patch: 混合载具 —— AirSim PhysXCar 车与车载 PIPCamera
#include "Vehicles/Car/CarPawn.h"
#include "PIPCamera.h"

APIPCamera* FCameraViewService::FindCarViewCamera(ACarPawn* Car)
{
    if (!Car)
    {
        return nullptr;
    }
    // BEIMING patch: 切上车默认第三人称追尾视角；依次回退驾驶位/前中/后中车载相机
    const auto Cameras = Car->getCameras();
    for (const char* Name : { "third_person", "driver", "front_center", "back_center" })
    {
        if (APIPCamera* Cam = Cameras.findOrDefault(Name, nullptr))
        {
            return Cam;
        }
    }
    return nullptr;
}

void FCameraViewService::RestoreCarView(APlayerController* PC, ACarPawn* Car)
{
    if (!PC || !Car)
    {
        return;
    }
    if (APIPCamera* Cam = FindCarViewCamera(Car))
    {
        Cam->showToScreen();
        PC->SetViewTarget(Cam);
    }
    else
    {
        PC->SetViewTarget(Car);
    }
}
