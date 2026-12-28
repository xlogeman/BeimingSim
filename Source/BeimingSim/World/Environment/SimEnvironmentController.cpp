#include "World/Environment/SimEnvironmentController.h"

#include "Engine/World.h"

#include "SimMode/SimModeBase.h"
#include "Weather/WeatherLib.h"

namespace
{
    ASimModeBase* ReadyEnvironmentSim(UWorld* World)
    {
        // SimMode 构造时已注册，物理世界要到 BeginPlay 后才能查询暂停状态。
        auto* Sim = ASimModeBase::getSimMode();
        return World && IsValid(Sim) && Sim->GetWorld() == World && Sim->HasActorBegunPlay() ? Sim : nullptr;
    }
}

bool FSimEnvironmentController::ReadState(FState& Out) const
{
    auto* Sim = ReadyEnvironmentSim(World);
    if (!Sim)
    {
        return false;
    }
    Out.Rain = UWeatherLib::getWeatherParamScalar(World, EWeatherParamScalar::WEATHER_PARAM_SCALAR_RAIN);
    Out.Snow = UWeatherLib::getWeatherParamScalar(World, EWeatherParamScalar::WEATHER_PARAM_SCALAR_SNOW);
    Out.Dust = UWeatherLib::getWeatherParamScalar(World, EWeatherParamScalar::WEATHER_PARAM_SCALAR_DUST);
    Out.Fog = UWeatherLib::getWeatherParamScalar(World, EWeatherParamScalar::WEATHER_PARAM_SCALAR_FOG);
    Out.bPaused = Sim->isPaused();
    return true;
}

bool FSimEnvironmentController::SetPaused(bool bPaused) const
{
    if (auto* Sim = ReadyEnvironmentSim(World))
    {
        Sim->pause(bPaused);
        return true;
    }
    return false;
}

void FSimEnvironmentController::ApplyLive(bool bWeatherEnabled, float Rain, float Snow, float Dust, float Fog,
    const FVector& WindNed, bool bPaused) const
{
    auto* Sim = ReadyEnvironmentSim(World);
    if (!Sim)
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

    Sim->setWind(msr::airlib::Vector3r(WindNed.X, WindNed.Y, WindNed.Z));
    Sim->pause(bPaused);
}

bool FSimEnvironmentController::ApplyTimeOfDay(int32 PresetIndex) const
{
    ASimModeBase* Sim = ReadyEnvironmentSim(World);
    if (!Sim)
    {
        UE_LOG(LogTemp, Warning, TEXT("SimEnvironment: 未找到 AirSim SimMode，时间模拟未应用"));
        return false;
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
    return true;
}
