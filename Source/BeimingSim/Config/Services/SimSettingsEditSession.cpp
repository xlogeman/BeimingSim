#include "SimSettingsEditSession.h"

void FSimSettingsEditSession::Begin(const FString& Path)
{
    if (Path != FilePath)
    {
        Reset();
        FilePath = Path;
    }
}

void FSimSettingsEditSession::Reset()
{
    PendingEdits.Reset();
    PendingNewDevices.Reset();
}

void FSimSettingsEditSession::Stash(const FSimSettingsEntry& Entry, TArray<FSimSettingParam> Params)
{
    auto& Pending = PendingEdits.FindOrAdd(Entry.DisplayName);
    Pending.Entry = Entry;
    Pending.Params = MoveTemp(Params);
}

void FSimSettingsEditSession::Restore(const FString& Name, TArray<FSimSettingParam>& EntryParams) const
{
    if (const FSimPendingEntryEdit* Pending = PendingEdits.Find(Name))
    {
        TMap<FString, FString> PendingValues;
        for (const FSimSettingParam& PendingParam : Pending->Params)
        {
            PendingValues.Add(PendingParam.Key, PendingParam.RawValue);
        }
        for (FSimSettingParam& Param : EntryParams)
        {
            if (Param.Type != 3)
            {
                if (const FString* Value = PendingValues.Find(Param.Key))
                {
                    Param.RawValue = *Value;
                }
            }
        }
    }
}

void FSimSettingsEditSession::AppendDevices(TArray<FSimSettingsEntry>& EntryRefs) const
{
    // 暂存的待添加设备以伪条目形式追加（settings.json 中尚不存在，点"保存"才写入）
    for (const FPendingNewDevice& Pending : PendingNewDevices)
    {
        FSimSettingsEntry Entry;
        Entry.Path = { TEXT("Vehicles"), Pending.VehicleName,
            Pending.DeviceCode >= 100 ? TEXT("Cameras") : TEXT("Sensors"), Pending.DeviceName };
        Entry.DisplayName = Pending.DisplayName;
        Entry.SensorType = Pending.DeviceCode >= 100 ? 0 : Pending.DeviceCode;
        Entry.bCamera = Pending.DeviceCode >= 100;
        EntryRefs.Add(Entry);
    }
}

FString FSimSettingsEditSession::AddDevice(const FString& VehicleName, const FString& DeviceName,
    int32 Code, TArray<FSimSettingParam> Params)
{
    auto& Pending = PendingNewDevices.AddDefaulted_GetRef();
    Pending.VehicleName = VehicleName;
    Pending.DeviceName = DeviceName;
    Pending.DeviceCode = Code;
    Pending.DisplayName = FString::Printf(TEXT("%s › %s（待保存）"), *VehicleName, *DeviceName);
    Pending.Params = MoveTemp(Params);
    return Pending.DisplayName;
}

bool FSimSettingsEditSession::CancelDevice(const FString& Name)
{
    const int32 Index = FindPendingDeviceIndex(Name);
    if (Index == INDEX_NONE)
    {
        return false;
    }
    Forget(Name);
    PendingNewDevices.RemoveAt(Index);
    return true;
}

int32 FSimSettingsEditSession::FindPendingDeviceIndex(const FString& DisplayName) const
{
    for (int32 i = 0; i < PendingNewDevices.Num(); ++i)
    {
        if (PendingNewDevices[i].DisplayName == DisplayName)
        {
            return i;
        }
    }
    return INDEX_NONE;
}

int32 FSimSettingsEditSession::FindPendingDeviceIndex(const FString& VehicleName, const FString& DeviceName) const
{
    for (int32 i = 0; i < PendingNewDevices.Num(); ++i)
    {
        if (PendingNewDevices[i].VehicleName == VehicleName && PendingNewDevices[i].DeviceName == DeviceName)
        {
            return i;
        }
    }
    return INDEX_NONE;
}
