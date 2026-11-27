#include "Config/Data/SimSettingsEntryService.h"

#include "Config/Data/SimSettingsRepository.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Policies/PrettyJsonPrintPolicy.h"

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

    bool LooksLikeNumber(const FString& Value)
    {
        const TCHAR* Chars = *Value;
        bool bHasDigit = false;
        for (int32 i = 0; Chars[i] != '\0'; ++i)
        {
            const TCHAR C = Chars[i];
            if (FChar::IsDigit(C)) { bHasDigit = true; continue; }
            if (C == '+' || C == '-' || C == '.' || C == 'e' || C == 'E') { continue; }
            return false;
        }
        return bHasDigit;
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

int32 FSimSettingsEntryService::DetectValueType(const FString& Value)
{
    const FString Trimmed = Value.TrimStartAndEnd();
    if (Trimmed.Equals(TEXT("true"), ESearchCase::IgnoreCase) ||
        Trimmed.Equals(TEXT("false"), ESearchCase::IgnoreCase))
    {
        return 0;
    }
    if (LooksLikeNumber(Trimmed))
    {
        return 1;
    }
    return 2;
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

        // 注入 FOV_Degrees 行：相机自身 CaptureSettings 场景项 > CameraDefaults 场景项 >
        // 默认 90（AirSim 未配置时 FOV 为 nan，即引擎组件默认 90）
        double FovValue = 90.0;
        bool bFoundFov = false;
        auto FindSceneFov = [&bFoundFov, &FovValue](const TSharedPtr<FJsonObject>& Section)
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
                        if (ImageType == 0 && Obj->TryGetNumberField(TEXT("FOV_Degrees"), FovValue))
                        {
                            bFoundFov = true;
                            return;
                        }
                    }
                }
            }
        };
        FindSceneFov(Target);
        if (!bFoundFov)
        {
            if (const TSharedPtr<FJsonObject> Defaults = NavigateObject(Root, { TEXT("CameraDefaults") }))
            {
                FindSceneFov(Defaults);
            }
        }
        const int32 InsertIndex = (OutParams.Num() > 0 && OutParams[0].Key == TEXT("Enabled")) ? 1 : 0;
        OutParams.Insert({ TEXT("FOV_Degrees"), FString::Printf(TEXT("%.1f"), FovValue), 1 }, InsertIndex);
    }
}

bool FSimSettingsEntryService::ApplyEntryParams(const FSimSettingsEntry& Entry,
    const TArray<FSimSettingParam>& Params, float ClockSpeed)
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

    // 相机条目：FOV_Degrees 不是相机对象的直接字段，而是写入该相机 CaptureSettings 的
    // 全部元素（与运行时 setCameraFoV 对所有 ImageType 生效的语义一致）；
    // 相机尚无 CaptureSettings 时补建 ImageType 0 的场景元素
    // （AirSim 无该配置时本就全用结构体默认值，因此新建条目只多出 FOV 一个有效字段）
    TArray<FSimSettingParam> RemainingParams;
    float PendingFov = 0.f;
    bool bApplyFov = false;
    for (const FSimSettingParam& Param : Params)
    {
        if (Entry.bCamera && Param.Key == TEXT("FOV_Degrees") && Param.Type != 3)
        {
            PendingFov = FCString::Atof(*Param.RawValue);
            bApplyFov = true;
            continue;
        }
        RemainingParams.Add(Param);
    }
    if (bApplyFov)
    {
        const TArray<TSharedPtr<FJsonValue>>* CaptureArray = nullptr;
        TSharedPtr<FJsonValue> CaptureField = Target->TryGetField(TEXT("CaptureSettings"));
        if (CaptureField.IsValid() && CaptureField->TryGetArray(CaptureArray) && CaptureArray && CaptureArray->Num() > 0)
        {
            for (const TSharedPtr<FJsonValue>& Elem : *CaptureArray)
            {
                if (const TSharedPtr<FJsonObject> CaptureObj = AsJsonObject(Elem))
                {
                    CaptureObj->SetNumberField(TEXT("FOV_Degrees"), PendingFov);
                }
            }
        }
        else
        {
            const TSharedPtr<FJsonObject> SceneCapture = MakeShared<FJsonObject>();
            SceneCapture->SetNumberField(TEXT("ImageType"), 0);
            SceneCapture->SetNumberField(TEXT("FOV_Degrees"), PendingFov);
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

    // 时钟速度（可选，与条目一次落盘、一次重建）
    if (ClockSpeed >= 0.f)
    {
        Root->SetNumberField(TEXT("ClockSpeed"), ClockSpeed);
        // 固化 SimMode 类型，避免重载时弹出"选择载具"对话框
        std::string SimModeName = msr::airlib::AirSimSettings::singleton().simmode_name;
        Root->SetStringField(TEXT("SimMode"),
            SimModeName.empty() ? TEXT("Multirotor") : UTF8_TO_TCHAR(SimModeName.c_str()));
    }

    // 序列化（美化缩进）→ 备份 → 落盘 → 重建 SimMode
    FString OutText;
    const auto Writer = TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&OutText);
    FJsonSerializer::Serialize(Root.ToSharedRef(), Writer.Get());
    Writer->Close();

    if (!Repository.PersistSettingsText(OutText))
    {
        return false;
    }
    UE_LOG(LogTemp, Log, TEXT("SimConfig: 条目 %s 已写回并重建 SimMode"), *Entry.DisplayName);

    return Repository.RecreateSimMode();
}
