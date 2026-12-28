#include "BeimingSimGameMode.h"
#include "Core/BeimingSimPlayerController.h"
#include "Switch/ControlTargetSwitcher.h"
#include "Config/SimConfigManager.h"
#include "Camera/PiP/CameraPiPManager.h"
#include "Engine/World.h"

ABeimingSimGameMode::ABeimingSimGameMode(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    PlayerControllerClass = ABeimingSimPlayerController::StaticClass();
}

void ABeimingSimGameMode::BeginPlay()
{
    Super::BeginPlay();

    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;

    // 生成操控目标切换器（含 Tab 侧滑菜单），无需在关卡中摆放
    GetWorld()->SpawnActor<AControlTargetSwitcher>(
        AControlTargetSwitcher::StaticClass(), FTransform::Identity, Params);

    // 生成仿真配置管理器（设备设置与 settings.json 保存）
    GetWorld()->SpawnActor<ASimConfigManager>(
        ASimConfigManager::StaticClass(), FTransform::Identity, Params);

    // 生成画中画镜头监视器（V 呼出镜头列表，点击弹出画中画小窗）
    GetWorld()->SpawnActor<ACameraPiPManager>(
        ACameraPiPManager::StaticClass(), FTransform::Identity, Params);
}
