#include "Config/Data/SimSettingsDeviceTemplates.h"

namespace FSimSettingsDeviceTemplates
{

void GetDeviceDefaultParams(int32 DeviceCode, TArray<FSimSettingParam>& OutParams)
{
    OutParams.Reset();
    if (DeviceCode >= 100)
    {
        // 相机（DeviceCode = 100+ImageType）：ImageType 固定只读，位姿/分辨率/FOV 可改
        OutParams.Add({ TEXT("Enabled"), TEXT("true"), 0 });
        OutParams.Add({ TEXT("ImageType"), FString::FromInt(DeviceCode - 100), 3 });
        OutParams.Add({ TEXT("X"), TEXT("0"), 1 });
        OutParams.Add({ TEXT("Y"), TEXT("0"), 1 });
        OutParams.Add({ TEXT("Z"), TEXT("0"), 1 });
        OutParams.Add({ TEXT("Pitch"), TEXT("0"), 1 });
        OutParams.Add({ TEXT("Roll"), TEXT("0"), 1 });
        OutParams.Add({ TEXT("Yaw"), TEXT("0"), 1 });
        OutParams.Add({ TEXT("Width"), TEXT("256"), 1 });
        OutParams.Add({ TEXT("Height"), TEXT("144"), 1 });
        OutParams.Add({ TEXT("FOV_Degrees"), TEXT("90"), 1 });
        return;
    }
    GetSensorDefaultParams(DeviceCode, OutParams);
}

void GetSensorDefaultParams(int32 SensorType, TArray<FSimSettingParam>& OutParams)
{
    OutParams.Reset();
    // 必备传感器（1-4）不提供 Enabled 开关，模板不带 Enabled（ApplyEntryParams 会强制写 true）
    const bool bEssential = IsEssentialSensorType(SensorType);
    if (!bEssential)
    {
        OutParams.Add({ TEXT("Enabled"), TEXT("true"), 0 });
    }
    OutParams.Add({ TEXT("SensorType"), FString::FromInt(SensorType), 1 });
    auto Num = [&OutParams](const TCHAR* Key, double Value)
    {
        OutParams.Add({ Key, FString::SanitizeFloat(Value), 1 });
    };
    switch (SensorType)
    {
    case 1: // 气压计
        Num(TEXT("PressureFactorSigma"), 0.000095);
        Num(TEXT("PressureFactorBias"), 0.0035);
        Num(TEXT("AltitudeFactorSigma"), 0.004);
        Num(TEXT("AltitudeFactorBias"), 0.1);
        break;
    case 2: // IMU
        Num(TEXT("AngularRandomWalk"), 0.0012);
        Num(TEXT("GyroBiasStabilityTau"), 600);
        Num(TEXT("GyroBiasStability"), 4.8e-5);
        Num(TEXT("VelocityRandomWalk"), 0.0028);
        Num(TEXT("AccelBiasStabilityTau"), 800);
        Num(TEXT("AccelBiasStability"), 4.2e-4);
        break;
    case 3: // GPS
        Num(TEXT("EphMean"), 0);
        Num(TEXT("EphStdev"), 3);
        Num(TEXT("EphemMean"), 0.001);
        Num(TEXT("EphemStdev"), 0.01);
        Num(TEXT("PositionFactorXY"), 0.1);
        Num(TEXT("PositionFactorZ"), 0.18);
        Num(TEXT("VelocityFactorXY"), 0.1);
        Num(TEXT("VelocityFactorZ"), 0.25);
        Num(TEXT("PositionMinAge"), 0.02);
        Num(TEXT("UpdateRate"), 250);
        break;
    case 4: // 磁力计
        Num(TEXT("NoiseSigma"), 0.0057);
        Num(TEXT("NoiseBias"), 0.0066);
        Num(TEXT("UpdateRate"), 260);
        break;
    case 5: // 距离传感器
        Num(TEXT("MinDistance"), 20);
        Num(TEXT("MaxDistance"), 1500);
        Num(TEXT("DrawDebugPoints"), 0);
        Num(TEXT("ExternalController"), 0);
        break;
    case 6: // Lidar
        Num(TEXT("NumberOfChannels"), 16);
        Num(TEXT("PointsPerSecond"), 100000);
        Num(TEXT("Range"), 10000);
        Num(TEXT("HorizontalFOV"), 360);
        Num(TEXT("VerticalFOVUpper"), 10);
        Num(TEXT("VerticalFOVLower"), -10);
        Num(TEXT("UpdateRate"), 26);
        break;
    case 7: // Echo（声呐/回波，射线式参数集）
        Num(TEXT("NumberOfTraces"), 10);
        Num(TEXT("ReflectionOpeningAngle"), 60);
        Num(TEXT("SensorLowerAzimuthLimit"), -45);
        Num(TEXT("SensorUpperAzimuthLimit"), 45);
        Num(TEXT("SensorLowerElevationLimit"), -45);
        Num(TEXT("SensorUpperElevationLimit"), 45);
        Num(TEXT("DistanceLimit"), 5);
        Num(TEXT("ReflectionLimit"), 5);
        Num(TEXT("MeasurementFrequency"), 2);
        Num(TEXT("PauseAfterMeasurement"), 0);
        break;
    case 8: // GPULidar
        Num(TEXT("PointsPerSecond"), 100000);
        Num(TEXT("CaptureWidth"), 256);
        Num(TEXT("CaptureHeight"), 256);
        Num(TEXT("Range"), 5000);
        Num(TEXT("HorizontalFOV"), 90);
        Num(TEXT("VerticalFOVUpper"), 10);
        Num(TEXT("VerticalFOVLower"), -10);
        Num(TEXT("UpdateRate"), 60);
        break;
    case 12: // 自研碰撞射线雷达（RaycastLidar，UE SceneQuery 射线，参数名对齐 initializeFromSettings）
        Num(TEXT("NumberOfChannels"), 64);
        Num(TEXT("Range"), 50);
        Num(TEXT("MeasurementsPerCycle"), 2048);
        Num(TEXT("RotationsPerSecond"), 10);
        Num(TEXT("HorizontalFOVStart"), 0);
        Num(TEXT("HorizontalFOVEnd"), 360);
        Num(TEXT("VerticalFOVUpper"), -15);
        Num(TEXT("VerticalFOVLower"), -45);
        Num(TEXT("GenerateNoise"), 0);
        Num(TEXT("GenerateIntensity"), 0);
        Num(TEXT("UpdateFrequency"), 10);
        Num(TEXT("StartupDelay"), 1);
        break;
    case 9: // 模板传感器（SensorTemplate，开发新传感器的骨架）
        Num(TEXT("MeasurementFrequency"), 2);
        Num(TEXT("PauseAfterMeasurement"), 0);
        Num(TEXT("UpdateFrequency"), 10);
        break;
    case 10: // UWB 定位（MarLocUwb）
        Num(TEXT("MeasurementFrequency"), 2);
        Num(TEXT("NumberOfTraces"), 10);
        Num(TEXT("SensorOpeningAngle"), 60);
        Num(TEXT("PauseAfterMeasurement"), 0);
        Num(TEXT("UpdateFrequency"), 10);
        break;
    case 11: // WiFi 测距（Wifi）
        Num(TEXT("MeasurementFrequency"), 2);
        Num(TEXT("NumberOfTraces"), 10);
        Num(TEXT("SensorOpeningAngle"), 60);
        Num(TEXT("PauseAfterMeasurement"), 0);
        Num(TEXT("UpdateFrequency"), 10);
        break;
    default:
        break;
    }

    // 位姿字段：机体固连传感器（气压计/GPS/磁力计）不解析位姿，其余类型均从
    // settings 读取 X/Y/Z/Pitch/Roll/Yaw（各 Params::initializeFromSettings，
    // 未写时按 nan→0 处理）。默认值 0 = 挂在机体原点、朝前
    const bool bSupportsPose = SensorType == 2 || (SensorType >= 5 && SensorType <= 12);
    if (bSupportsPose)
    {
        Num(TEXT("X"), 0);
        Num(TEXT("Y"), 0);
        Num(TEXT("Z"), 0);
        Num(TEXT("Pitch"), 0);
        Num(TEXT("Roll"), 0);
        Num(TEXT("Yaw"), 0);
    }
}

}
