#pragma once

#include "CoreMinimal.h"

class UWorld;

/**
 * 机型级 settings 文件切换：Documents/AirSim 下存在 settings_<机型>.json 时设为生效文件
 * 并重建 SimMode；不存在则沿用默认 settings.json。
 * SimHUD 的重建第二阶段延迟 0.5s，故调用方在返回 true 后需延迟 1.0s 执行 ResetSimulation。
 */
class FDroneSettingsSwitcher
{
public:
    explicit FDroneSettingsSwitcher(UWorld* InWorld) : World(InWorld) {}

    /** true=已触发 SimMode 重建（调用方延迟 reset）；false=已立即 reset 或无需重建 */
    bool SwitchModelSettings(const FString& ModelName);

    /**
     * 解析机型应生效的 settings 文件名：Documents/AirSim 下存在 settings_<机型>.json
     * 时返回该文件名，否则返回默认 "settings.json"。
     * 机型切换与配置面板打开共用此逻辑，保证两者看到/写回的是同一个文件。
     */
    static FString ResolveSettingsFileName(const FString& ModelName);

    /** 通过 AirSim SimMode 重置仿真：载具回初始位姿 + 飞控/物理重置 */
    static void ResetSimulation(UWorld* World);

private:
    UWorld* World = nullptr;
};
