#include "World/Environment/SimEnvironmentController.h"

#include "Engine/World.h"

#include "SimMode/SimModeBase.h"
#include "Weather/WeatherLib.h"

void FSimEnvironmentController::ApplyLive(bool bWeatherEnabled, float Rain, float Snow, float Dust, float Fog,
    const FVector& WindNed, bool bPaused) const
{
    if (!World)
    {
        return;
    }

    // 天气（与 WorldSimApi::enableWeather/setWeatherParameter 同一底层实现）
    if (UWeatherLib::getIsWeatherEnabled(World) != bWeatherEnabled)
    {
        UWeatherLib::setWeatherEnabled(World, bWeatherEnabled);
    }
    UWeatherLib::setWeatherParamScalar(World, EWeatherParamScalar::WEATHER_PARAM_SCALAR_RAIN, Rain);
    UWeatherLib::setWeatherParamScalar(World, EWeatherParamScalar::WEATHER_PARAM_SCALAR_SNOW, Snow);
    UWeatherLib::setWeatherParamScalar(World, EWeatherParamScalar::WEATHER_PARAM_SCALAR_DUST, Dust);
    UWeatherLib::setWeatherParamScalar(World, EWeatherParamScalar::WEATHER_PARAM_SCALAR_FOG, Fog);

    if (ASimModeBase* Sim = ASimModeBase::getSimMode())
    {
        // 风：与 RPC API simSetWind 相同入口，NED 框 m/s，作用于物理引擎
        Sim->setWind(msr::airlib::Vector3r(WindNed.X, WindNed.Y, WindNed.Z));

        // 暂停（AirSim 侧暂停物理，渲染与 UI 继续走）
        Sim->pause(bPaused);
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("SimConfig: 未找到 AirSim SimMode，风/暂停未应用"));
    }
}

void FSimEnvironmentController::ApplyTimeOfDay(int32 PresetIndex) const
{
    ASimModeBase* Sim = ASimModeBase::getSimMode();
    if (!Sim)
    {
        UE_LOG(LogTemp, Warning, TEXT("SimConfig: 未找到 AirSim SimMode，时间模拟未应用"));
        return;
    }

    // start_datetime 格式 %Y-%m-%d %H:%M:%S（固定日期，太阳位置随时刻变化）
    static const std::string Datetimes[] = {
        "2026-06-01 06:30:00", // 清晨
        "2026-06-01 12:00:00", // 正午
        "2026-06-01 18:30:00", // 黄昏
        "2026-06-01 22:00:00", // 夜晚
    };
    if (PresetIndex >= 0 && PresetIndex < 4)
    {
        Sim->setTimeOfDay(true, Datetimes[PresetIndex], /*is_start_datetime_dst*/ false,
            /*celestial_clock_speed*/ 1.f, /*update_interval_secs*/ 60.f, /*move_sun*/ true);
    }
    else
    {
        Sim->setTimeOfDay(false, "", false, 1.f, 60.f, true);
    }
}
