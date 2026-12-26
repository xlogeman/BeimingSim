#include "SimSettingsSaveService.h"
#include "SimSettingsEditSession.h"
#include <cstdlib>
#include "Config/Data/SimSettingsDeviceService.h"
#include "Config/Data/SimSettingsEntryService.h"
#include "Config/Data/SimSettingsRepository.h"

bool FSimSettingsSaveService::Save(const FSimSettingsRepository& Repository,
    const FSimSettingsEditSession& Session, FString& Error)
{
    if (!Session.Matches(Repository.GetSettingsFilePath()))
    {
        Error = TEXT("配置文件已切换，请重新打开面板");
        return false;
    }
    const auto Draft = Repository.LoadSettingsRoot(&Error);
    if (!Draft || !Stage(Draft, Session, Error))
    {
        return false;
    }
    if (!Session.Matches(Repository.GetSettingsFilePath()) || !Repository.PersistRoot(Draft))
    {
        Error = TEXT("配置写入失败，修改已保留，请检查文件路径和写入权限");
        return false;
    }
    return true;
}

bool FSimSettingsSaveService::Stage(const TSharedPtr<FJsonObject>& Draft,
    const FSimSettingsEditSession& Session, FString& Error)
{
    Error.Reset();
    if (!Draft)
    {
        Error = TEXT("配置内容为空");
        return false;
    }
    // Atod 会把非法文本静默转换为零或部分数值，先验证整段输入。
    const auto Validate = [&Error](const FString& Name, const TArray<FSimSettingParam>& Params)
    {
        for (const auto& Param : Params)
        {
            if (Param.Type != 1)
            {
                continue;
            }
            const FString Value = Param.RawValue.TrimStartAndEnd();
            const FTCHARToUTF8 Encoded(*Value);
            char* End = nullptr;
            const double Number = std::strtod(Encoded.Get(), &End);
            if (Value.IsEmpty() || !End || *End != 0 || !FMath::IsFinite(Number))
            {
                Error = FString::Printf(TEXT("%s 的 %s 需要有效数字，未保存任何更改"), *Name, *Param.Key);
                return false;
            }
        }
        return true;
    };
    for (const auto& Pair : Session.Edits())
    {
        if (!Validate(Pair.Key, Pair.Value.Params))
        {
            return false;
        }
        if (Session.FindPendingDeviceIndex(Pair.Key) == INDEX_NONE &&
            !FSimSettingsEntryService::StageApplyEntryParams(Draft, Pair.Value.Entry, Pair.Value.Params))
        {
            Error = FString::Printf(TEXT("无法更新条目 %s，未保存任何更改"), *Pair.Key);
            return false;
        }
    }
    for (const auto& Device : Session.Devices())
    {
        const auto* Edit = Session.Edits().Find(Device.DisplayName);
        const auto& Params = Edit ? Edit->Params : Device.Params;
        if (!Edit && !Validate(Device.DisplayName, Params))
        {
            return false;
        }
        const auto Vehicle = FSimSettingsRepository::NavigateObject(Draft, { TEXT("Vehicles"), Device.VehicleName });
        if (!Vehicle)
        {
            Error = TEXT("找不到载具 ") + Device.VehicleName;
            return false;
        }
        for (const TCHAR* Group : { TEXT("Sensors"), TEXT("Cameras") })
        {
            const TSharedPtr<FJsonObject>* Devices = nullptr;
            if (Vehicle->HasField(Group) && (!Vehicle->TryGetObjectField(Group, Devices) ||
                (*Devices)->HasField(Device.DeviceName)))
            {
                Error = FString::Printf(TEXT("设备 %s 重名或设备列表格式错误，未保存任何更改"), *Device.DeviceName);
                return false;
            }
        }
        const bool bAdded = Device.DeviceCode >= 100
            ? FSimSettingsDeviceService::StageAddVehicleCamera(Draft, Device.VehicleName, Device.DeviceName, Device.DeviceCode - 100, Params)
            : FSimSettingsDeviceService::StageAddVehicleSensor(Draft, Device.VehicleName, Device.DeviceName, Device.DeviceCode, Params);
        if (!bAdded)
        {
            Error = TEXT("无法添加设备 ") + Device.DeviceName;
            return false;
        }
    }
    return true;
}
