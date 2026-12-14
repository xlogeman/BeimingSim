#include "Config/Data/SimSettingsEntryService.h"

#include "Config/Data/SimSettingsRepository.h"
#include "Config/Data/SimSettingsDeviceTemplates.h"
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
        if (!FSimSettingsDeviceTemplates::IsEssentialSensorType(Entry.SensorType))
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
    if (FSimSettingsDeviceTemplates::IsEssentialSensorType(Entry.SensorType))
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
        // 取值优先级：相机自身 CaptureSettings（ImageType 0 场景项）>
        // 相机自身任意 ImageType 元素（BEIMING fix：depth_cam 只有 ImageType 1，此前会
        // 直接跳到 CameraDefaults，面板永远显示 960x540/FOV90，看起来像参数被还原）>
        // CameraDefaults 场景项 > 默认值（FOV 90，分辨率 256x144）
        auto FindCaptureValues = [&FovValue, &WidthValue, &HeightValue,
            &bFoundFov, &bFoundWidth, &bFoundHeight](const TSharedPtr<FJsonObject>& Section, bool bSceneOnly)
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
                        if (bSceneOnly && ImageType != 0)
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
        FindCaptureValues(Target, true);
        if (!bFoundFov || !bFoundWidth || !bFoundHeight)
        {
            FindCaptureValues(Target, false);
        }
        if (!bFoundFov || !bFoundWidth || !bFoundHeight)
        {
            if (const TSharedPtr<FJsonObject> Defaults = NavigateObject(Root, { TEXT("CameraDefaults") }))
            {
                FindCaptureValues(Defaults, true);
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
    if (FSimSettingsDeviceTemplates::IsEssentialSensorType(Entry.SensorType))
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
        if (FSimSettingsDeviceTemplates::IsEssentialSensorType(Entry.SensorType) && Param.Key == TEXT("Enabled"))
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

    // 序列化（美化缩进）→ 落盘（生效由调用方统一热换装）
    FString OutText;
    FSimSettingsRepository::SerializeSettings(Root, OutText);

    if (!Repository.PersistSettingsText(OutText))
    {
        return false;
    }
    UE_LOG(LogTemp, Log, TEXT("SimConfig: 条目 %s 已写回（只落盘，由调用方统一热生效）"), *Entry.DisplayName);
    return true;
}
