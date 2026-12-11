#include "Drone/Services/DroneAirframeHotSwap.h"

#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Misc/Paths.h"

// 机型 settings 文件解析（与 Tab 切换回退逻辑共用一套）
#include "Switch/Services/SettingsFileSwitcher.h"
// AirSim 侧：SimMode（暂停物理）、PawnSimApi（相机/灯光刷新）、
// MultirotorPawnSimApi（物理参数+传感器热换装）、SimHUD（生效文件名）
#include "SimHUD/SimHUD.h"
#include "SimMode/SimModeBase.h"
#include "PawnSimApi.h"
#include "Vehicles/Multirotor/MultirotorPawnSimApi.h"
#include "vehicles/multirotor/firmwares/mavlink/MavLinkMultirotorApi.hpp"
// settings 文件路径与 VehicleSetting 解析
#include "common/Settings.hpp"
#include "common/AirSimSettings.hpp"

namespace
{
    ASimModeBase* FindSimMode(UWorld* World)
    {
        for (TActorIterator<ASimModeBase> It(World); It; ++It)
        {
            return *It;
        }
        return nullptr;
    }

    ASimHUD* FindSimHUD(UWorld* World)
    {
        for (TActorIterator<ASimHUD> It(World); It; ++It)
        {
            return *It;
        }
        return nullptr;
    }

    // 定位（第一架）多旋翼的 PawnSimApi/MultirotorPawnSimApi 与其 Pawn
    struct FHotSwapTarget
    {
        MultirotorPawnSimApi* MultirotorApi = nullptr;
        PawnSimApi* PawnApi = nullptr;
        APawn* Pawn = nullptr;
    };

    FHotSwapTarget FindHotSwapTarget(ASimModeBase* SimMode)
    {
        FHotSwapTarget Target;
        if (!SimMode)
        {
            return Target;
        }
        auto* Provider = SimMode->getApiProvider();
        if (!Provider)
        {
            return Target;
        }
        for (msr::airlib::VehicleSimApiBase* SimApi : Provider->getVehicleSimApis())
        {
            // 本 SimMode（Multirotor）下所有 SimApi 都是 PawnSimApi 派生
            auto* PawnApi = static_cast<PawnSimApi*>(SimApi);
            auto* MultirotorApi = static_cast<MultirotorPawnSimApi*>(PawnApi);
            if (MultirotorApi)
            {
                Target.PawnApi = PawnApi;
                Target.MultirotorApi = MultirotorApi;
                Target.Pawn = PawnApi->getPawn();
                break;
            }
        }
        return Target;
    }

    // 共用执行体：解析文件 → 替换 singleton 载具槽位 → 暂停物理 → 热换装 →
    // 相机/灯光刷新 → 恢复物理。SettingsFileName 为 Documents/AirSim 下的文件名
    bool HotSwapFromFile(UWorld* World, const FString& SettingsFileName)
    {
        ASimModeBase* SimMode = FindSimMode(World);
        const FHotSwapTarget Target = FindHotSwapTarget(SimMode);
        if (!SimMode || !Target.MultirotorApi || !Target.PawnApi)
        {
            UE_LOG(LogTemp, Warning,
                TEXT("AirframeHotSwap: 未找到 SimMode 或多旋翼 SimApi，无法热换装"));
            return false;
        }

        const std::string VehicleName = Target.PawnApi->getVehicleName();
        const std::string FullPath = msr::airlib::Settings::getUserDirectoryFullPath(
            TCHAR_TO_UTF8(*SettingsFileName));

        // 1. 解析目标机型配置（临时借用 Settings 单例，解析完自动恢复原 settings）
        auto& Settings = msr::airlib::AirSimSettings::singleton();
        auto Parsed = msr::airlib::AirSimSettings::loadVehicleSettingFromFile(
            FullPath, VehicleName, Settings.sensor_defaults, Settings.camera_defaults);
        if (!Parsed)
        {
            UE_LOG(LogTemp, Warning,
                TEXT("AirframeHotSwap: 解析 %s 失败（文件不存在或缺少载具 %s）"),
                *SettingsFileName, UTF8_TO_TCHAR(VehicleName.c_str()));
            return false;
        }

        // 2. 替换载具配置：必须通过插件模块导出的 installVehicleSetting——
        //    header-only AirLib 使 AirSimSettings::singleton() 在游戏模块与
        //    AirSim 插件模块各有一份实例，直接改本模块那份对 PawnSimApi 侧
        //    （相机/灯光刷新读 getVehicleSetting()）完全不可见，相机永远
        //    使用主 settings.json 的旧位置（切 X100/X300 画面不在 settings 位）
        const msr::airlib::AirSimSettings::VehicleSetting* NewSetting =
            MultirotorPawnSimApi::installVehicleSetting(
                VehicleName, std::move(Parsed));
        if (!NewSetting)
        {
            return false;
        }

        // 3. 暂停物理 → 断开 PX4 → 原地热换装 → 相机/灯光刷新 → 整体重置回
        //    初始起飞点 → 恢复物理 → 重连 PX4。
        //    各机型使用各自的 PX4 实例（连接参数不同），切换即断开重连——
        //    与旧"重建 SimMode"流程等效，但不销毁 SimMode/不卡顿
        msr::airlib::MavLinkMultirotorApi* MavApi = nullptr;
        if (NewSetting->vehicle_type == msr::airlib::AirSimSettings::kVehicleTypePX4)
        {
            MavApi = static_cast<msr::airlib::MavLinkMultirotorApi*>(
                Target.MultirotorApi->getVehicleApi());
        }

        SimMode->pause(true);
        // BEIMING hotswap: pause 只拦新拍不排在途拍——先等物理线程当前一拍
        // （可能正在更新 RaycastLidar 等传感器）执行完，再动传感器/物理对象，
        // 否则游戏线程销毁传感器与物理线程更新并发 → UAF 崩溃
        SimMode->waitForPhysicsDrain();
        if (MavApi)
        {
            MavApi->disconnect();
        }
        bool bOk = Target.MultirotorApi->swapAirframe(NewSetting);
        if (bOk)
        {
            Target.PawnApi->refreshCamerasAndLightsFromSettings();
            // 整体重置：位姿回初始起飞点、飞控/传感器状态清零（reset 内部
            // 会依次复位 Pawn 位姿、vehicle_api_ 与物理机身）
            Target.PawnApi->reset();
        }
        SimMode->pause(false);
        if (bOk && MavApi)
        {
            MavApi->connect();
        }

        if (bOk)
        {
            UE_LOG(LogTemp, Log,
                TEXT("AirframeHotSwap: 已热换装为 %s（settings=%s，PX4 已重连，位姿已重置回起飞点）"),
                UTF8_TO_TCHAR(VehicleName.c_str()), *SettingsFileName);
        }
        else
        {
            UE_LOG(LogTemp, Error,
                TEXT("AirframeHotSwap: 热换装失败（settings=%s），保留原机型配置"),
                *SettingsFileName);
        }
        return bOk;
    }
} // namespace

bool FDroneAirframeHotSwap::SwapToModel(UWorld* World, const FString& ModelName)
{
    // 机型专属 settings 文件存在则用之，否则回退默认 settings_drone.json（与老路线一致）
    const FString TargetFile = FSettingsFileSwitcher::ResolveSettingsFileName(ModelName);

    // 先热换装，成功后再把 HUD 的"生效 settings 文件"指向该机型：
    // 后续配置面板保存/回读落到正确文件
    if (!HotSwapFromFile(World, TargetFile))
    {
        return false;
    }
    if (ASimHUD* HUD = FindSimHUD(World))
    {
        HUD->SetActiveSettingsFileName(TargetFile);
    }
    return true;
}

bool FDroneAirframeHotSwap::HotApplyActiveSettingsFile(UWorld* World)
{
    // 配置面板编辑的就是 HUD 当前"生效 settings 文件"，保存后按它重新解析热换装
    ASimHUD* HUD = FindSimHUD(World);
    if (!HUD)
    {
        UE_LOG(LogTemp, Warning, TEXT("AirframeHotSwap: 未找到 SimHUD，无法确定生效 settings 文件"));
        return false;
    }
    const FString ActiveFile = HUD->GetActiveSettingsFileName();
    return HotSwapFromFile(World, ActiveFile.IsEmpty() ? TEXT("settings_drone.json") : ActiveFile);
}
