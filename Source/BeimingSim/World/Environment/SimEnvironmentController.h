#pragma once

#include "CoreMinimal.h"

class UWorld;

/**
 * 仿真环境运行时控制：天气/风/暂停/时间预设，直接调用 AirSim 运行时 setter，
 * 不写 settings.json、不重建 SimMode。
 */
class FSimEnvironmentController
{
public:
    explicit FSimEnvironmentController(UWorld* InWorld) : World(InWorld) {}

    void ApplyLive(bool bWeatherEnabled, float Rain, float Snow, float Dust, float Fog,
        const FVector& WindNed, bool bPaused) const;
    void ApplyTimeOfDay(int32 PresetIndex) const;

private:
    UWorld* World = nullptr;
};
