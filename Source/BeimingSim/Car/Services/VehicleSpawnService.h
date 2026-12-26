#pragma once

#include "CoreMinimal.h"

class ACarPawn;
class UWorld;

/**
 * 车辆生成服务（BEIMING patch：混合载具）：与 FCharacterSpawnService 同一模式的
 * 无状态工具集 —— 车辆专属 settings 注入、运行时生成/复用 ACarPawn、
 * 切图后把全部 AirSim 载具复位回出生点。
 * Possession 切换/相机恢复等状态编排仍归 AControlTargetSwitcher。
 */
class FVehicleSpawnService
{
public:
    /** 场景中第一辆 ACarPawn（无则 nullptr）；SimMode 延迟生成时可能尚未就绪 */
    static ACarPawn* FindCarPawn(UWorld* World);

    /**
     * 解析 Documents/AirSim/settings_<VehicleSettingsKey>.json 的 Vehicles.<VehicleSpawnName>
     * 条目并注入 AirSim settings 单例（经插件导出的 installVehicleSetting，见
     * MultirotorPawnSimApi）。文件/条目缺失或解析失败返回 false（回退默认配置）。
     */
    static bool ApplyCarSettingsFromFile(
        const FString& VehicleSettingsKey, const FString& VehicleSpawnName);

    /**
     * 找车（无则通过 SimMode createVehicleAtRuntime 生成一辆 PhysXCar，
     * 出生点取无人机后方 8m 离地 2m），成功写入 OutCar 并返回 true
     */
    static bool EnsureCarPawn(UWorld* World, const FString& VehicleSpawnName, ACarPawn*& OutCar);

    /**
     * 把全部 AirSim 载具（无人机/车）复位回各自初始出生点。
     * 套路与 FSettingsFileSwitcher::ResetSimulation 一致：暂停物理 →
     * 等物理线程收尾（避免与传感器更新并发 UAF）→ 逐载具 reset → 恢复物理。
     * 切图后新地形高度与旧图无关，不复位的话载具可能悬空或埋进地形。
     */
    static void ResetAirSimVehiclesToSpawn(UWorld* World);
};
