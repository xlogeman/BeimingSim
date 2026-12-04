#include "Config/Data/SimSettingsDeviceService.h"

#include "Config/Data/SimSettingsRepository.h"
#include "Config/Data/SimSettingsDeviceTemplates.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"

// 注：包装函数需避免与其它 cpp 匿名命名空间里的同名函数在 Unity Build 中重名冲突，
// 本文件直接调用 FSimSettingsRepository 的静态 JSON 工具。

bool FSimSettingsDeviceService::AddVehicleSensor(const FString& VehicleName,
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

    const TSharedPtr<FJsonObject> Sensors = FSimSettingsRepository::NavigateOrCreateObject(Root,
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
        FSimSettingsDeviceTemplates::GetSensorDefaultParams(SensorType, Template);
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

bool FSimSettingsDeviceService::AddVehicleCamera(const FString& VehicleName,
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

    const TSharedPtr<FJsonObject> Cameras = FSimSettingsRepository::NavigateOrCreateObject(Root,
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

bool FSimSettingsDeviceService::HasVehicleDevice(const FString& VehicleName, const FString& DeviceName) const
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

bool FSimSettingsDeviceService::CanRemoveVehicleDevice(const FSimSettingsEntry& Entry) const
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
    // 多旋翼必备传感器（气压计/IMU/GPS/磁力计）不可删，与 Enabled 强约束同一策略
    if (!Entry.bCamera && FSimSettingsDeviceTemplates::IsEssentialSensorType(Entry.SensorType))
    {
        return false;
    }
    return true;
}

bool FSimSettingsDeviceService::RemoveVehicleDevice(const FSimSettingsEntry& Entry)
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
    if (!Entry.bCamera && FSimSettingsDeviceTemplates::IsEssentialSensorType(Entry.SensorType))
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
