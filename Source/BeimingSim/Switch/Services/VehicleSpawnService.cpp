#include "Switch/Services/VehicleSpawnService.h"
#include "Switch/Services/SettingsFileSwitcher.h"

#include "EngineUtils.h"
#include "Engine/World.h"

// BEIMING patch: 混合载具 —— AirSim PhysXCar 车（车辆类别切换目标）
#include "Vehicles/Car/CarPawn.h"
// BEIMING patch: installVehicleSetting —— 车辆专属配置注入插件侧 settings 单例的导出入口
#include "Vehicles/Multirotor/MultirotorPawnSimApi.h"
// 无人机 Pawn：车辆出生点取无人机位置旁
#include "Vehicles/Multirotor/FlyingPawn.h"
// SimMode：场景无车时通过 createVehicleAtRuntime 现场生成 PhysXCar（同步登记
// settings 单例与 ApiProvider，RPC API 随之可用）；切图复位载具也经它暂停物理
#include "SimMode/SimModeBase.h"
// PawnSimApi：切图后载具复位（reset 位姿回初始出生点、API 状态清零）
#include "PawnSimApi.h"
// settings 单例：loadVehicleSettingFromFile 解析车辆专属配置
#include "common/AirSimSettings.hpp"

ACarPawn* FVehicleSpawnService::FindCarPawn(UWorld* World)
{
    for (TActorIterator<ACarPawn> It(World); It; ++It)
    {
        return *It;
    }
    return nullptr;
}

bool FVehicleSpawnService::ApplyCarSettingsFromFile(
    const FString& VehicleSettingsKey, const FString& VehicleSpawnName)
{
    if (!FSettingsFileSwitcher::ModelSettingsFileExists(VehicleSettingsKey))
    {
        return false;
    }
    const FString FileName = FSettingsFileSwitcher::ResolveSettingsFileName(VehicleSettingsKey);
    const std::string FullPath = msr::airlib::Settings::getUserDirectoryFullPath(
        TCHAR_TO_UTF8(*FileName));

    // 1. 解析车辆专属配置（临时借用 Settings 单例加载文件，解析完自动恢复原 settings）
    auto& Settings = msr::airlib::AirSimSettings::singleton();
    auto Parsed = msr::airlib::AirSimSettings::loadVehicleSettingFromFile(
        FullPath, TCHAR_TO_UTF8(*VehicleSpawnName),
        Settings.sensor_defaults, Settings.camera_defaults);
    if (!Parsed)
    {
        UE_LOG(LogTemp, Warning,
            TEXT("ControlSwitcher: 解析 %s 失败（文件不存在或缺少载具 %s），车辆沿用默认配置"),
            *FileName, *VehicleSpawnName);
        return false;
    }

    // 2. 注入 AirSim 插件模块的 settings 单例（必须经插件导出的 installVehicleSetting，
    //    header-only AirLib 使各模块各有一份单例实例，游戏模块直改对 PawnSimApi 侧不可见）。
    //    后续 createVehicleAtRuntime 检测到单例已有该载具条目，不再用默认配置覆盖
    if (!MultirotorPawnSimApi::installVehicleSetting(
            TCHAR_TO_UTF8(*VehicleSpawnName), std::move(Parsed)))
    {
        return false;
    }
    UE_LOG(LogTemp, Log, TEXT("ControlSwitcher: 已注入车辆专属配置（settings=%s，载具 %s）"),
        *FileName, *VehicleSpawnName);
    return true;
}

bool FVehicleSpawnService::EnsureCarPawn(UWorld* World, const FString& VehicleSpawnName, ACarPawn*& OutCar)
{
    OutCar = FindCarPawn(World);
    if (OutCar)
    {
        return true;
    }
    // 场景无车：通过 SimMode 运行时生成一辆 PhysXCar（settings 单例与
    // ApiProvider 同步登记，RPC API 立即可用，flylab 可直接接管）。
    // 出生点取无人机位置旁的地面上方一点，避免与障碍重叠；找不到 SimMode
    // （尚未初始化）时报错返回，下次点击重试
    ASimModeBase* SimMode = nullptr;
    for (TActorIterator<ASimModeBase> It(World); It; ++It)
    {
        SimMode = *It;
        break;
    }
    if (!SimMode)
    {
        UE_LOG(LogTemp, Warning, TEXT("ControlSwitcher: 未找到 SimMode，无法生成车辆，请稍后重试"));
        return false;
    }
    msr::airlib::Pose SpawnPose;
    // 无人机后方 8m、离地 2m（NED z 向下为正），朝向与无人机一致偏 180°
    for (TActorIterator<AFlyingPawn> It(World); It; ++It)
    {
        AFlyingPawn* Drone = *It;
        const auto& Ned = SimMode->getGlobalNedTransform();
        const FVector Back = Drone->GetActorLocation()
            - Drone->GetActorForwardVector() * 800.f + FVector(0, 0, 200.f);
        SpawnPose.position = Ned.toGlobalNed(Back);
        const auto& DronePose = Ned.toGlobalNed(Drone->GetActorTransform());
        SpawnPose.orientation = DronePose.orientation;
        break;
    }
    const std::string VehicleName = TCHAR_TO_UTF8(*VehicleSpawnName);
    if (!SimMode->createVehicleAtRuntime(VehicleName, "physxcar", SpawnPose, ""))
    {
        UE_LOG(LogTemp, Warning, TEXT("ControlSwitcher: 车辆 %s 生成失败（查看 AirSim 日志）"),
            *VehicleSpawnName);
        return false;
    }
    OutCar = FindCarPawn(World);
    if (!OutCar)
    {
        // createVehicleAtRuntime 同步生成 Pawn，到这里必然存在
        UE_LOG(LogTemp, Warning, TEXT("ControlSwitcher: 车辆已登记但未找到 ACarPawn"));
        return false;
    }
    UE_LOG(LogTemp, Log, TEXT("ControlSwitcher: 已生成车辆 %s（physxcar）"), *VehicleSpawnName);
    return true;
}

void FVehicleSpawnService::ResetAirSimVehiclesToSpawn(UWorld* World)
{
    // 与机型热换装同套路：暂停物理 → 等物理线程当前一拍收尾（否则与传感器
    // 更新并发有 UAF 风险）→ 逐载具 reset（位姿回初始出生点、API/飞控状态清零）
    // → 恢复物理。reset 只动 AirSim 载具，人物/车辆常驻 Pawn 的其它状态不受影响
    ASimModeBase* SimMode = nullptr;
    for (TActorIterator<ASimModeBase> It(World); It; ++It)
    {
        SimMode = *It;
        break;
    }
    if (!SimMode || !SimMode->getApiProvider())
    {
        UE_LOG(LogTemp, Warning, TEXT("ControlSwitcher: 未找到 SimMode，跳过载具复位"));
        return;
    }

    SimMode->pause(true);
    SimMode->waitForPhysicsDrain();
    for (msr::airlib::VehicleSimApiBase* SimApi : SimMode->getApiProvider()->getVehicleSimApis())
    {
        if (auto* PawnApi = static_cast<PawnSimApi*>(SimApi))
        {
            PawnApi->reset();
        }
    }
    SimMode->pause(false);
    UE_LOG(LogTemp, Log, TEXT("ControlSwitcher: 已复位全部 AirSim 载具回出生点"));
}
