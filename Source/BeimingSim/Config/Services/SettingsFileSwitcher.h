#pragma once

#include "CoreMinimal.h"

class UWorld;

/**
 * 类别/机型级 settings 文件切换：Documents/AirSim 下存在 settings_<名>.json 时设为
 * 生效文件并重建 SimMode；不存在则沿用默认 settings_drone.json。
 * 名字不限于机型：无人机机型用 settings_<机型>.json，车辆类别用 settings_car.json。
 * SimHUD 的重建第二阶段延迟 0.5s，故调用方在返回 true 后需延迟 1.0s 执行 ResetSimulation。
 */
class FSettingsFileSwitcher
{
public:
    explicit FSettingsFileSwitcher(UWorld* InWorld) : World(InWorld) {}

    /** true=已触发 SimMode 重建（调用方延迟 reset）；false=已立即 reset 或无需重建 */
    bool SwitchModelSettings(const FString& ModelName);

    /**
     * 解析指定类别/机型应生效的 settings 文件名：Documents/AirSim 下存在
     * settings_<名>.json 时返回该文件名，否则返回默认 "settings_drone.json"。
     * 机型切换、车辆切换与配置面板打开共用此逻辑，保证三者看到/写回的是同一个文件。
     */
    static FString ResolveSettingsFileName(const FString& ModelName);

    /** Documents/AirSim 下是否存在该类别/机型的专属配置文件（区分"专属配置"与"回退默认"用） */
    static bool ModelSettingsFileExists(const FString& ModelName);

    /** 通过 AirSim SimMode 重置仿真：载具回初始位姿 + 飞控/物理重置 */
    static void ResetSimulation(UWorld* World);

private:
    UWorld* World = nullptr;
};
