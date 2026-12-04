#include "Config/Data/SimSettingsEntryService.h"

#include "Config/Data/SimSettingsRepository.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"

#include "common/AirSimSettings.hpp"

namespace
{
    // 把仓储里的 JSON 路径工具引入本文件，保持条目枚举逻辑不变
    TSharedPtr<FJsonObject> AsJsonObject(const TSharedPtr<FJsonValue>& Value)
    {
        return FSimSettingsRepository::AsJsonObject(Value);
    }

    TSharedPtr<FJsonObject> NavigateObject(const TSharedPtr<FJsonObject>& Root, const TArray<FString>& Path)
    {
        return FSimSettingsRepository::NavigateObject(Root, Path);
    }

    TSharedPtr<FJsonObject> NavigateOrCreateObject(const TSharedPtr<FJsonObject>& Root, const TArray<FString>& Path)
    {
        return FSimSettingsRepository::NavigateOrCreateObject(Root, Path);
    }

    /**
     * 多旋翼飞行必不可少的传感器类型（AirLib SensorBase.hpp）：
     * 1 气压计 / 2 IMU / 3 GPS / 4 磁力计。
     * 缺一不可，不向用户开放 Enabled 开关（面板不显示，写回时强制为 true）。
     */
    bool IsEssentialSensorType(int32 SensorType)
    {
        return SensorType >= 1 && SensorType <= 4;
    }
}

void FSimSettingsEntryService::GetEntryList(TArray<FSimSettingsEntry>& OutEntries) const
{
    OutEntries.Reset();
    const TSharedPtr<FJsonObject> Root = Repository.LoadSettingsRoot();
    if (!Root)
    {
        return;
    }

    auto MakeEntry = [](TArray<FString>&& InPath, const FString& DisplayName,
        int32 SensorType = 0, bool bSynthetic = false, bool bCamera = false)
    {
        FSimSettingsEntry Entry;
        Entry.Path = MoveTemp(InPath);
        Entry.DisplayName = DisplayName;
        Entry.SensorType = SensorType;
        Entry.bSynthetic = bSynthetic;
        Entry.bCamera = bCamera;
        return Entry;
    };

    // 根设置：顶层标量（ClockType/ViewMode/ClockSpeed/InitialInstanceSegmentation 等）
    OutEntries.Add(MakeEntry({}, TEXT("根设置")));

    // 顶层对象段（Wind/OriginGeopoint/TimeOfDay/Recording/Annotation/CameraDefaults/PawnPaths…）
    // 与数组段（ExternalCameras/SubWindows/WorldLights…，逐元素展开）
    for (const auto& Pair : Root->Values)
    {
        // UE 5.8 中 FJsonObject 键类型为 UE::FSharedString，需显式转 FString
        const FString Key(Pair.Key.Len(), *Pair.Key);
        if (Key == TEXT("Vehicles") || Key == TEXT("DefaultSensors"))
        {
            continue; // 下面单独枚举
        }
        if (Pair.Value->Type == EJson::Object)
        {
            OutEntries.Add(MakeEntry({ Key }, Key));
        }
        else if (Pair.Value->Type == EJson::Array)
        {
            const TArray<TSharedPtr<FJsonValue>>* Array = nullptr;
            if (Pair.Value->TryGetArray(Array) && Array)
            {
                for (int32 i = 0; i < Array->Num(); ++i)
                {
                    if (AsJsonObject((*Array)[i]).IsValid())
                    {
                        OutEntries.Add(MakeEntry({ Key, FString::Printf(TEXT("#%d"), i) },
                            FString::Printf(TEXT("%s #%d"), *Key, i)));
                    }
                }
            }
        }
    }

    bool bHasSensorEntries = false;

    // 全局默认传感器段
    if (const TSharedPtr<FJsonObject> DefaultSensors = NavigateObject(Root, { TEXT("DefaultSensors") }))
    {
        for (const auto& Pair : DefaultSensors->Values)
        {
            const FString Name(Pair.Key.Len(), *Pair.Key);
            int32 Type = 0;
            if (const TSharedPtr<FJsonObject> Obj = AsJsonObject(Pair.Value))
            {
                double Num = 0;
                Obj->TryGetNumberField(TEXT("SensorType"), Num);
                Type = static_cast<int32>(Num);
            }
            OutEntries.Add(MakeEntry({ TEXT("DefaultSensors"), Name },
                FString::Printf(TEXT("全局 %s"), *Name), Type));
            bHasSensorEntries = true;
        }
    }

    // 各载具：载具本体、其相机、其传感器
    if (const TSharedPtr<FJsonObject> Vehicles = NavigateObject(Root, { TEXT("Vehicles") }))
    {
        for (const auto& Pair : Vehicles->Values)
        {
            const TSharedPtr<FJsonObject> Vehicle = AsJsonObject(Pair.Value);
            if (!Vehicle.IsValid())
            {
                continue;
            }
            const FString VehicleName(Pair.Key.Len(), *Pair.Key);
            OutEntries.Add(MakeEntry({ TEXT("Vehicles"), VehicleName }, VehicleName));

            if (const TSharedPtr<FJsonObject> Cameras = NavigateObject(Vehicle, { TEXT("Cameras") }))
            {
                for (const auto& CameraPair : Cameras->Values)
                {
                    if (AsJsonObject(CameraPair.Value).IsValid())
                    {
                        const FString CameraName(CameraPair.Key.Len(), *CameraPair.Key);
                        OutEntries.Add(MakeEntry(
                            { TEXT("Vehicles"), VehicleName, TEXT("Cameras"), CameraName },
                            FString::Printf(TEXT("%s › %s"), *VehicleName, *CameraName),
                            0, false, true));
                    }
                }
            }

            if (const TSharedPtr<FJsonObject> Sensors = NavigateObject(Vehicle, { TEXT("Sensors") }))
            {
                for (const auto& SensorPair : Sensors->Values)
                {
                    const FString SensorName(SensorPair.Key.Len(), *SensorPair.Key);
                    int32 Type = 0;
                    if (const TSharedPtr<FJsonObject> Obj = AsJsonObject(SensorPair.Value))
                    {
                        double Num = 0;
                        Obj->TryGetNumberField(TEXT("SensorType"), Num);
                        Type = static_cast<int32>(Num);
                    }
                    OutEntries.Add(MakeEntry(
                        { TEXT("Vehicles"), VehicleName, TEXT("Sensors"), SensorName },
                        FString::Printf(TEXT("%s › %s"), *VehicleName, *SensorName),
                        Type));
                    bHasSensorEntries = true;
                }
            }
        }
    }

    // 传感器完全未定义时，合成多旋翼内置默认四件套
    // （与 AirSimSettings::createDefaultSensorSettings 一致，应用时自动落盘 DefaultSensors 段）
    if (!bHasSensorEntries)
    {
        struct FDefaultSensor { int32 Type; const TCHAR* Name; };
        const FDefaultSensor Defaults[] = {
            { 2, TEXT("imu") }, { 4, TEXT("magnetometer") },
            { 3, TEXT("gps") }, { 1, TEXT("barometer") },
        };
        for (const FDefaultSensor& Default : Defaults)
        {
            OutEntries.Add(MakeEntry({ TEXT("DefaultSensors"), Default.Name },
                FString::Printf(TEXT("全局 %s（内置默认）"), Default.Name),
                Default.Type, true));
        }
    }
}

void FSimSettingsEntryService::GetDeviceDefaultParams(int32 DeviceCode, TArray<FSimSettingParam>& OutParams)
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

void FSimSettingsEntryService::GetSensorDefaultParams(int32 SensorType, TArray<FSimSettingParam>& OutParams)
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

bool FSimSettingsEntryService::AddVehicleSensor(const FString& VehicleName,
    const FString& SensorName, int32 SensorType, const TArray<FSimSettingParam>& Params)
{
    if (VehicleName.IsEmpty() || SensorName.IsEmpty() || SensorType <= 0)
    {
        UE_LOG(LogTemp, Warning, TEXT("SimConfig: 添加设备参数无效（载具/设备名/类型）"));
        return false;
    }

    const TSharedPtr<FJsonObject> Root = Repository.LoadSettingsRoot();
    if (!Root)
    {
        UE_LOG(LogTemp, Warning, TEXT("SimConfig: 添加设备失败，无法读取 %s"), *Repository.GetSettingsFilePath());
        return false;
    }

    const TSharedPtr<FJsonObject> Sensors = NavigateOrCreateObject(Root,
        { TEXT("Vehicles"), VehicleName, TEXT("Sensors") });
    if (!Sensors.IsValid())
    {
        UE_LOG(LogTemp, Warning, TEXT("SimConfig: 无法定位载具 %s 的 Sensors 段"), *VehicleName);
        return false;
    }
    if (Sensors->HasField(SensorName))
    {
        UE_LOG(LogTemp, Warning, TEXT("SimConfig: 设备 %s 已存在于载具 %s"), *SensorName, *VehicleName);
        return false;
    }

    // 按调用方给的参数列表写入（UI 从类型默认模板生成全部参数行，用户可改值后传入；
    // 参数为空时回落类型默认模板，兼容旧调用）
    TArray<FSimSettingParam> Template = Params;
    if (Template.Num() == 0)
    {
        GetSensorDefaultParams(SensorType, Template);
    }
    const TSharedPtr<FJsonObject> SensorObj = MakeShared<FJsonObject>();
    for (const FSimSettingParam& Param : Template)
    {
        switch (Param.Type)
        {
        case 0:
            SensorObj->SetBoolField(Param.Key, Param.RawValue == TEXT("true"));
            break;
        case 1:
            SensorObj->SetNumberField(Param.Key, FCString::Atod(*Param.RawValue));
            break;
        default:
            SensorObj->SetStringField(Param.Key, Param.RawValue);
            break;
        }
    }
    Sensors->SetField(SensorName, MakeShared<FJsonValueObject>(SensorObj));

    FString OutText;
    FSimSettingsRepository::SerializeSettings(Root, OutText);

    if (!Repository.PersistSettingsText(OutText))
    {
        return false;
    }
    UE_LOG(LogTemp, Log, TEXT("SimConfig: 载具 %s 新增设备 %s（类型 %d，%d 个参数），落盘完成，由调用方热生效"),
        *VehicleName, *SensorName, SensorType, Template.Num());
    return true;
}

bool FSimSettingsEntryService::AddVehicleCamera(const FString& VehicleName,
    const FString& CameraName, int32 ImageType, const TArray<FSimSettingParam>& Params)
{
    if (VehicleName.IsEmpty() || CameraName.IsEmpty())
    {
        UE_LOG(LogTemp, Warning, TEXT("SimConfig: 添加相机参数无效（载具/相机名）"));
        return false;
    }

    const TSharedPtr<FJsonObject> Root = Repository.LoadSettingsRoot();
    if (!Root)
    {
        UE_LOG(LogTemp, Warning, TEXT("SimConfig: 添加相机失败，无法读取 %s"), *Repository.GetSettingsFilePath());
        return false;
    }

    const TSharedPtr<FJsonObject> Cameras = NavigateOrCreateObject(Root,
        { TEXT("Vehicles"), VehicleName, TEXT("Cameras") });
    if (!Cameras.IsValid())
    {
        UE_LOG(LogTemp, Warning, TEXT("SimConfig: 无法定位载具 %s 的 Cameras 段"), *VehicleName);
        return false;
    }
    if (Cameras->HasField(CameraName))
    {
        UE_LOG(LogTemp, Warning, TEXT("SimConfig: 相机 %s 已存在于载具 %s"), *CameraName, *VehicleName);
        return false;
    }

    // 相机对象：Enabled + 单个 CaptureSettings 场景项（ImageType 决定 RGB/深度/分割等成像类型）。
    // 位姿/分辨率/FOV 均由 UI 参数行传入（默认 0/256/144/90），找不到对应键时用默认
    auto FindValue = [&Params](const TCHAR* Key, double Default) -> double
    {
        for (const FSimSettingParam& Param : Params)
        {
            if (Param.Key == Key)
            {
                return FCString::Atod(*Param.RawValue);
            }
        }
        return Default;
    };
    const TSharedPtr<FJsonObject> Capture = MakeShared<FJsonObject>();
    Capture->SetNumberField(TEXT("ImageType"), ImageType);
    Capture->SetNumberField(TEXT("Width"), FindValue(TEXT("Width"), 256));
    Capture->SetNumberField(TEXT("Height"), FindValue(TEXT("Height"), 144));
    Capture->SetNumberField(TEXT("FOV_Degrees"), FindValue(TEXT("FOV_Degrees"), 90));

    const TSharedPtr<FJsonObject> CameraObj = MakeShared<FJsonObject>();
    // Enabled 行存 "true"/"false" 文本（不能 Atod，"true" 会解析成 0），缺省 true
    bool bEnabled = true;
    for (const FSimSettingParam& Param : Params)
    {
        if (Param.Key == TEXT("Enabled"))
        {
            bEnabled = Param.RawValue.ToLower() != TEXT("false");
            break;
        }
    }
    CameraObj->SetBoolField(TEXT("Enabled"), bEnabled);
    // 位姿字段（AirSim createCameraSetting 从相机对象顶层读 X/Y/Z/Pitch/Roll/Yaw）
    CameraObj->SetNumberField(TEXT("X"), FindValue(TEXT("X"), 0));
    CameraObj->SetNumberField(TEXT("Y"), FindValue(TEXT("Y"), 0));
    CameraObj->SetNumberField(TEXT("Z"), FindValue(TEXT("Z"), 0));
    CameraObj->SetNumberField(TEXT("Pitch"), FindValue(TEXT("Pitch"), 0));
    CameraObj->SetNumberField(TEXT("Roll"), FindValue(TEXT("Roll"), 0));
    CameraObj->SetNumberField(TEXT("Yaw"), FindValue(TEXT("Yaw"), 0));
    CameraObj->SetArrayField(TEXT("CaptureSettings"),
        { MakeShared<FJsonValueObject>(Capture) });
    Cameras->SetField(CameraName, MakeShared<FJsonValueObject>(CameraObj));

    FString OutText;
    FSimSettingsRepository::SerializeSettings(Root, OutText);

    if (!Repository.PersistSettingsText(OutText))
    {
        return false;
    }
    UE_LOG(LogTemp, Log, TEXT("SimConfig: 载具 %s 新增相机 %s（ImageType %d），落盘完成，由调用方热生效"),
        *VehicleName, *CameraName, ImageType);
    return true;
}

bool FSimSettingsEntryService::HasVehicleDevice(const FString& VehicleName, const FString& DeviceName) const
{
    // 重名预检：设备名是否已存在于载具的 Sensors 或 Cameras 段（读盘查询，不修改）
    const TSharedPtr<FJsonObject> Root = Repository.LoadSettingsRoot();
    if (!Root)
    {
        return false;
    }
    const TSharedPtr<FJsonObject>* VehiclesPtr = nullptr;
    const TSharedPtr<FJsonObject>* VehiclePtr = nullptr;
    const TSharedPtr<FJsonObject>* GroupPtr = nullptr;
    if (!Root->TryGetObjectField(TEXT("Vehicles"), VehiclesPtr) ||
        !(*VehiclesPtr)->TryGetObjectField(VehicleName, VehiclePtr))
    {
        return false;
    }
    if ((*VehiclePtr)->TryGetObjectField(TEXT("Sensors"), GroupPtr) && (*GroupPtr)->HasField(DeviceName))
    {
        return true;
    }
    return (*VehiclePtr)->TryGetObjectField(TEXT("Cameras"), GroupPtr) && (*GroupPtr)->HasField(DeviceName);
}

bool FSimSettingsEntryService::CanRemoveVehicleDevice(const FSimSettingsEntry& Entry) const
{
    // 仅校验不落盘：与 RemoveVehicleDevice 同一拒绝规则（供 UI 弹确认框前预检）
    if (Entry.Path.Num() != 4 || Entry.Path[0] != TEXT("Vehicles") ||
        (Entry.Path[2] != TEXT("Sensors") && Entry.Path[2] != TEXT("Cameras")))
    {
        return false;
    }
    if (Entry.bSynthetic)
    {
        return false;
    }
    if (!Entry.bCamera && Entry.SensorType >= 1 && Entry.SensorType <= 4)
    {
        return false;
    }
    return true;
}

bool FSimSettingsEntryService::RemoveVehicleDevice(const FSimSettingsEntry& Entry)
{
    // 仅支持载具级设备条目：Vehicles/<载具>/Sensors|Cameras/<设备名>
    if (Entry.Path.Num() != 4 || Entry.Path[0] != TEXT("Vehicles") ||
        (Entry.Path[2] != TEXT("Sensors") && Entry.Path[2] != TEXT("Cameras")))
    {
        UE_LOG(LogTemp, Warning, TEXT("SimConfig: 删除设备仅支持载具级传感器/相机条目（当前选中 %s）"),
            *Entry.DisplayName);
        return false;
    }
    // bSynthetic 条目是"settings 中无定义、面板展示内置默认"，无对象可删
    if (Entry.bSynthetic)
    {
        UE_LOG(LogTemp, Warning, TEXT("SimConfig: 设备 %s 在 settings 中无定义（内置默认展示），不可删除"),
            *Entry.DisplayName);
        return false;
    }
    // 多旋翼必备传感器（气压计/IMU/GPS/磁力计）不可删，与 Enabled 强约束同一策略
    if (!Entry.bCamera && Entry.SensorType >= 1 && Entry.SensorType <= 4)
    {
        UE_LOG(LogTemp, Warning, TEXT("SimConfig: 设备 %s 为多旋翼必备传感器（气压计/IMU/GPS/磁力计），不可删除"),
            *Entry.DisplayName);
        return false;
    }

    const TSharedPtr<FJsonObject> Root = Repository.LoadSettingsRoot();
    if (!Root)
    {
        UE_LOG(LogTemp, Warning, TEXT("SimConfig: 删除设备失败，无法读取 %s"), *Repository.GetSettingsFilePath());
        return false;
    }

    const TSharedPtr<FJsonObject>* VehiclesPtr = nullptr;
    const TSharedPtr<FJsonObject>* VehiclePtr = nullptr;
    const TSharedPtr<FJsonObject>* GroupPtr = nullptr;
    if (!Root->TryGetObjectField(Entry.Path[0], VehiclesPtr) ||
        !(*VehiclesPtr)->TryGetObjectField(Entry.Path[1], VehiclePtr) ||
        !(*VehiclePtr)->TryGetObjectField(Entry.Path[2], GroupPtr))
    {
        UE_LOG(LogTemp, Warning, TEXT("SimConfig: 删除设备失败，settings 中不存在路径 %s"),
            *FString::Join(Entry.Path, TEXT(" › ")));
        return false;
    }
    if (!(*GroupPtr)->HasField(Entry.Path[3]))
    {
        UE_LOG(LogTemp, Warning, TEXT("SimConfig: 设备 %s 不存在于载具 %s 的 %s 段"),
            *Entry.Path[3], *Entry.Path[1], *Entry.Path[2]);
        return false;
    }

    (*GroupPtr)->RemoveField(Entry.Path[3]);

    FString OutText;
    FSimSettingsRepository::SerializeSettings(Root, OutText);
    if (!Repository.PersistSettingsText(OutText))
    {
        return false;
    }
    UE_LOG(LogTemp, Log, TEXT("SimConfig: 已删除载具 %s 的设备 %s（%s），由调用方热生效"),
        *Entry.Path[1], *Entry.Path[3], *Entry.Path[2]);
    return true;
}

void FSimSettingsEntryService::GetEntryParams(const FSimSettingsEntry& Entry, TArray<FSimSettingParam>& OutParams) const
{
    OutParams.Reset();

    // 合成条目：json 里还没有，给一个最小骨架（Enabled/SensorType），应用时创建
    if (Entry.bSynthetic)
    {
        // 必备传感器不提供 Enabled 开关（策略见 IsEssentialSensorType 注释）
        if (!IsEssentialSensorType(Entry.SensorType))
        {
            OutParams.Add({ TEXT("Enabled"), TEXT("true"), 0 });
        }
        OutParams.Add({ TEXT("SensorType"), FString::FromInt(Entry.SensorType), 1 });
        return;
    }

    const TSharedPtr<FJsonObject> Root = Repository.LoadSettingsRoot();
    if (!Root)
    {
        return;
    }
    const TSharedPtr<FJsonObject> Target = NavigateObject(Root, Entry.Path);
    if (!Target.IsValid())
    {
        return;
    }

    for (const auto& Pair : Target->Values)
    {
        FSimSettingParam Param;
        Param.Key = FString(Pair.Key.Len(), *Pair.Key);
        const TSharedPtr<FJsonValue>& Value = Pair.Value;
        switch (Value->Type)
        {
        case EJson::Boolean:
            Param.Type = 0;
            Param.RawValue = Value->AsBool() ? TEXT("true") : TEXT("false");
            break;
        case EJson::Number:
            Param.Type = 1;
            Param.RawValue = FString::SanitizeFloat(Value->AsNumber());
            break;
        case EJson::String:
            Param.Type = 2;
            Param.RawValue = Value->AsString();
            break;
        default:
            // 对象/数组等复合字段不在此编辑：有枚举子条目的走下拉框，
            // 其余（如相机的 NoiseSettings/Gimbal）在 settings.json 手工编辑后重建同样生效
            continue;
        }
        OutParams.Add(Param);
    }

    // 必备传感器：Enabled 策略见 IsEssentialSensorType 注释
    if (IsEssentialSensorType(Entry.SensorType))
    {
        for (int32 i = 0; i < OutParams.Num(); ++i)
        {
            if (OutParams[i].Key == TEXT("Enabled"))
            {
                OutParams.RemoveAt(i);
                break;
            }
        }
    }

    // Enabled 是传感器/相机存在的前提，统一提到参数列表第一位
    // （json 里 Enabled 写在什么位置都会被移到最前，保证面板上第一眼就能看到总开关）
    for (int32 i = 0; i < OutParams.Num(); ++i)
    {
        if (OutParams[i].Key == TEXT("Enabled"))
        {
            FSimSettingParam Enabled = MoveTemp(OutParams[i]);
            OutParams.RemoveAt(i);
            OutParams.Insert(MoveTemp(Enabled), 0);
            break;
        }
    }

    // 相机条目：json 未显式写 Enabled 时注入默认 true 行，保证面板始终有开关可调
    // （AirSimSettings::createCameraSetting 已支持解析 Enabled，写回后重建 SimMode 生效）
    if (Entry.bCamera)
    {
        bool bHasEnabled = false;
        for (const FSimSettingParam& Param : OutParams)
        {
            if (Param.Key == TEXT("Enabled"))
            {
                bHasEnabled = true;
                break;
            }
        }
        if (!bHasEnabled)
        {
            OutParams.Insert({ TEXT("Enabled"), TEXT("true"), 0 }, 0);
        }

        // 注入 FOV_Degrees/Width/Height 行：三者都是相机 CaptureSettings 场景项里的字段，
        // 面板以伪参数形式编辑，应用时写回该相机 CaptureSettings 的全部元素；
        // 取值优先级：相机自身 CaptureSettings（ImageType 0 场景项）> CameraDefaults 场景项 >
        // 默认值（AirSim 未配置时 FOV 为 nan 即引擎默认 90，分辨率为 256x144）
        double FovValue = 90.0;
        double WidthValue = 256.0;
        double HeightValue = 144.0;
        bool bFoundFov = false;
        bool bFoundWidth = false;
        bool bFoundHeight = false;
        auto FindSceneValues = [&FovValue, &WidthValue, &HeightValue,
            &bFoundFov, &bFoundWidth, &bFoundHeight](const TSharedPtr<FJsonObject>& Section)
        {
            const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
            TSharedPtr<FJsonValue> Field = Section->TryGetField(TEXT("CaptureSettings"));
            if (Field.IsValid() && Field->TryGetArray(Arr) && Arr)
            {
                for (const TSharedPtr<FJsonValue>& Elem : *Arr)
                {
                    if (const TSharedPtr<FJsonObject> Obj = AsJsonObject(Elem))
                    {
                        double ImageType = -1;
                        Obj->TryGetNumberField(TEXT("ImageType"), ImageType);
                        if (ImageType != 0)
                        {
                            continue;
                        }
                        double Num = 0;
                        if (Obj->TryGetNumberField(TEXT("FOV_Degrees"), Num))
                        {
                            FovValue = Num;
                            bFoundFov = true;
                        }
                        if (Obj->TryGetNumberField(TEXT("Width"), Num))
                        {
                            WidthValue = Num;
                            bFoundWidth = true;
                        }
                        if (Obj->TryGetNumberField(TEXT("Height"), Num))
                        {
                            HeightValue = Num;
                            bFoundHeight = true;
                        }
                    }
                }
            }
        };
        FindSceneValues(Target);
        if (!bFoundFov || !bFoundWidth || !bFoundHeight)
        {
            if (const TSharedPtr<FJsonObject> Defaults = NavigateObject(Root, { TEXT("CameraDefaults") }))
            {
                FindSceneValues(Defaults);
            }
        }
        const int32 InsertIndex = (OutParams.Num() > 0 && OutParams[0].Key == TEXT("Enabled")) ? 1 : 0;
        OutParams.Insert({ TEXT("FOV_Degrees"), FString::Printf(TEXT("%.1f"), FovValue), 1 }, InsertIndex);
        OutParams.Insert({ TEXT("Width"), FString::FromInt(static_cast<int32>(WidthValue)), 1 }, InsertIndex + 1);
        OutParams.Insert({ TEXT("Height"), FString::FromInt(static_cast<int32>(HeightValue)), 1 }, InsertIndex + 2);
    }
}

bool FSimSettingsEntryService::ApplyEntryParams(const FSimSettingsEntry& Entry,
    const TArray<FSimSettingParam>& Params)
{
    const TSharedPtr<FJsonObject> Root = Repository.LoadSettingsRoot();
    if (!Root)
    {
        UE_LOG(LogTemp, Warning, TEXT("SimConfig: 参数写回失败，无法读取 %s"), *Repository.GetSettingsFilePath());
        return false;
    }

    // 定位目标对象；合成条目（内置默认传感器）自动创建缺失的段
    TSharedPtr<FJsonObject> Target;
    if (Entry.bSynthetic)
    {
        Target = NavigateOrCreateObject(Root, Entry.Path);
        if (!Target.IsValid())
        {
            UE_LOG(LogTemp, Warning, TEXT("SimConfig: 无法创建条目路径"));
            return false;
        }
        if (!Target->HasField(TEXT("SensorType")))
        {
            Target->SetNumberField(TEXT("SensorType"), Entry.SensorType);
        }
        if (!Target->HasField(TEXT("Enabled")))
        {
            Target->SetBoolField(TEXT("Enabled"), true);
        }
    }
    else
    {
        Target = NavigateObject(Root, Entry.Path);
        if (!Target.IsValid())
        {
            UE_LOG(LogTemp, Warning, TEXT("SimConfig: 条目定位失败：%s"), *Entry.DisplayName);
            return false;
        }
    }

    // 必备传感器：Enabled 策略见 IsEssentialSensorType 注释
    if (IsEssentialSensorType(Entry.SensorType))
    {
        Target->SetBoolField(TEXT("Enabled"), true);
    }

    // 相机条目：FOV_Degrees/Width/Height 是伪参数，不是相机对象的直接字段，而是写入该相机
    // CaptureSettings 的全部元素（与运行时 setCameraFoV 对所有 ImageType 生效的语义一致）；
    // 相机尚无 CaptureSettings 时补建 ImageType 0 的场景元素
    // （AirSim 无该配置时本就全用结构体默认值，因此新建条目只多出被编辑的有效字段）
    TArray<FSimSettingParam> RemainingParams;
    TMap<FString, double> PendingCaptureValues;
    for (const FSimSettingParam& Param : Params)
    {
        if (Entry.bCamera && Param.Type != 3 &&
            (Param.Key == TEXT("FOV_Degrees") || Param.Key == TEXT("Width") || Param.Key == TEXT("Height")))
        {
            PendingCaptureValues.Add(Param.Key, FCString::Atod(*Param.RawValue));
            continue;
        }
        RemainingParams.Add(Param);
    }
    if (PendingCaptureValues.Num() > 0)
    {
        const TArray<TSharedPtr<FJsonValue>>* CaptureArray = nullptr;
        TSharedPtr<FJsonValue> CaptureField = Target->TryGetField(TEXT("CaptureSettings"));
        if (CaptureField.IsValid() && CaptureField->TryGetArray(CaptureArray) && CaptureArray && CaptureArray->Num() > 0)
        {
            for (const TSharedPtr<FJsonValue>& Elem : *CaptureArray)
            {
                if (const TSharedPtr<FJsonObject> CaptureObj = AsJsonObject(Elem))
                {
                    for (const auto& Pair : PendingCaptureValues)
                    {
                        CaptureObj->SetNumberField(Pair.Key, Pair.Value);
                    }
                }
            }
        }
        else
        {
            const TSharedPtr<FJsonObject> SceneCapture = MakeShared<FJsonObject>();
            SceneCapture->SetNumberField(TEXT("ImageType"), 0);
            for (const auto& Pair : PendingCaptureValues)
            {
                SceneCapture->SetNumberField(Pair.Key, Pair.Value);
            }
            Target->SetArrayField(TEXT("CaptureSettings"),
                { MakeShared<FJsonValueObject>(SceneCapture) });
        }
    }

    // 应用键值（Type==3 为只读展示项，跳过）
    for (const FSimSettingParam& Param : RemainingParams)
    {
        if (Param.Type == 3 || Param.Key.IsEmpty())
        {
            continue;
        }
        // 必备传感器的 Enabled 不接受写回（含"新增参数"手工添加 Enabled 的场合）
        if (IsEssentialSensorType(Entry.SensorType) && Param.Key == TEXT("Enabled"))
        {
            continue;
        }
        switch (Param.Type)
        {
        case 0:
            Target->SetBoolField(Param.Key,
                Param.RawValue == TEXT("true") || Param.RawValue == TEXT("1"));
            break;
        case 1:
            Target->SetNumberField(Param.Key, FCString::Atod(*Param.RawValue));
            break;
        default:
            Target->SetStringField(Param.Key, Param.RawValue);
            break;
        }
    }

    // 序列化（美化缩进）→ 备份 → 落盘（生效由调用方统一热换装）
    FString OutText;
    FSimSettingsRepository::SerializeSettings(Root, OutText);

    if (!Repository.PersistSettingsText(OutText))
    {
        return false;
    }
    UE_LOG(LogTemp, Log, TEXT("SimConfig: 条目 %s 已写回（只落盘，由调用方统一热生效）"), *Entry.DisplayName);
    return true;
}
