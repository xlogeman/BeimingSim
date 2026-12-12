#include "Switch/Services/SettingsFileSwitcher.h"

#include "EngineUtils.h"
#include "Engine/World.h"
#include "Misc/Paths.h"

#include "SimHUD/SimHUD.h"
#include "SimMode/SimModeBase.h"
#include "common/Settings.hpp"

FString FSettingsFileSwitcher::ResolveSettingsFileName(const FString& ModelName)
{
    // 每个类别/机型一个配置文件（同在 Documents/AirSim 下）：
    //   Documents/AirSim/settings_drone.json    —— 无人机默认/共用配置（启动生效文件）
    //   Documents/AirSim/settings_<名>.json     —— 机型/类别专属配置（可选）：
    //                                              无人机机型为 settings_<机型>.json，车辆为 settings_car.json
    FString SafeName = FPaths::MakeValidFileName(ModelName);
    const FString ModelFileName = FString::Printf(TEXT("settings_%s.json"), *SafeName);
    const FString ModelFilePath = FPaths::ConvertRelativePathToFull(
        FString(msr::airlib::Settings::getUserDirectoryFullPath(TCHAR_TO_UTF8(*ModelFileName)).c_str()));

    if (FPaths::FileExists(ModelFilePath))
    {
        return ModelFileName;
    }
    UE_LOG(LogTemp, Log, TEXT("ControlSwitcher: 未找到 %s，%s 沿用默认 settings_drone.json"),
        *ModelFilePath, *ModelName);
    return TEXT("settings_drone.json");
}

bool FSettingsFileSwitcher::ModelSettingsFileExists(const FString& ModelName)
{
    FString SafeName = FPaths::MakeValidFileName(ModelName);
    const FString ModelFileName = FString::Printf(TEXT("settings_%s.json"), *SafeName);
    const FString ModelFilePath = FPaths::ConvertRelativePathToFull(
        FString(msr::airlib::Settings::getUserDirectoryFullPath(TCHAR_TO_UTF8(*ModelFileName)).c_str()));
    return FPaths::FileExists(ModelFilePath);
}

bool FSettingsFileSwitcher::SwitchModelSettings(const FString& ModelName)
{
    ASimHUD* HUD = nullptr;
    for (TActorIterator<ASimHUD> It(World); It; ++It)
    {
        HUD = *It;
        break;
    }
    if (!HUD)
    {
        UE_LOG(LogTemp, Warning, TEXT("ControlSwitcher: 未找到 AirSim SimHUD，仅重置仿真、不切换配置文件"));
        ResetSimulation(World);
        return false;
    }

    // 目标文件由共用解析逻辑决定（专属文件存在则用之，否则默认 settings_drone.json）；
    // 配置面板打开时也走同一解析，保证面板编辑的文件与重建生效的文件一致
    const FString TargetFile = ResolveSettingsFileName(ModelName);

    // 生效文件没变（如重复选同一机型）时无需重建 SimMode，直接整体重置
    if (HUD->GetActiveSettingsFileName().Equals(TargetFile, ESearchCase::IgnoreCase))
    {
        ResetSimulation(World);
        return false;
    }

    // 覆盖 HUD 的"生效文件名"并原地重建 SimMode（重读文件、重启 API server）；
    // BEIMING patch: 重建第二阶段（销毁旧 SimMode + 重建）现在延迟 0.5s（见
    // ASimHUD::RecreateSimMode，给 RPC server 辅助关停线程留 quiesce 时间），
    // 因此整体重置延迟到 1.0s，确保落在新 SimMode 创建之后
    UE_LOG(LogTemp, Log, TEXT("ControlSwitcher: %s 切换配置文件为 %s，重建 SimMode"), *ModelName, *TargetFile);
    HUD->SetSettingsFileAndRecreate(TargetFile);
    return true;
}

void FSettingsFileSwitcher::ResetSimulation(UWorld* World)
{
    if (!World)
    {
        return;
    }
    // SimMode 由 AirSim 的 SimHUD 在运行时动态生成。reset() 会把所有载具瞬移回
    // 初始起飞位姿（TeleportPhysics）并重置飞控与物理引擎，效果等同重新点击 Play
    for (TActorIterator<ASimModeBase> It(World); It; ++It)
    {
        // BEIMING fix: reset() 会清空传感器内部状态（如 GPS DelayLine 的 std::list），
        // 必须先暂停物理并等物理线程当前一拍执行完，否则与 worldUpdatorAsync 线程
        // 并发访问同一 list → UAF（EXCEPTION_ACCESS_VIOLATION reading 0xffffffff...）
        ASimModeBase* SimMode = *It;
        SimMode->pause(true);
        SimMode->waitForPhysicsDrain();
        SimMode->reset();
        SimMode->pause(false);
        return;
    }
    UE_LOG(LogTemp, Warning, TEXT("ControlSwitcher: 未找到 AirSim SimMode，跳过位置重置"));
}
