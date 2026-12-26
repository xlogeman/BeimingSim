#pragma once

#include "Config/Types/SimSettingsTypes.h"

/** 暂存的待添加设备（"添加设备"选项卡暂存，点"保存"才写入 settings.json 并热生效） */
struct FPendingNewDevice
{
    FString VehicleName;
    FString DeviceName;
    /** 添加设备下拉框的设备编号（100+ 为相机） */
    int32 DeviceCode = 0;
    /** 左侧参数配置列表的显示名（"载具 › 设备名（待保存）"） */
    FString DisplayName;
    TArray<FSimSettingParam> Params;
};

/** 单个条目的未保存修改（条目 + 当时的完整参数值） */
struct FSimPendingEntryEdit
{
    FSimSettingsEntry Entry;
    TArray<FSimSettingParam> Params;
};

class FSimSettingsEditSession
{
public:
    void Begin(const FString& Path);
    bool Matches(const FString& Path) const { return !Path.IsEmpty() && Path == FilePath; }
    bool HasChanges() const { return !PendingEdits.IsEmpty() || !PendingNewDevices.IsEmpty(); }
    void Reset();
    void Stash(const FSimSettingsEntry& Entry, TArray<FSimSettingParam> Params);
    void Restore(const FString& Name, TArray<FSimSettingParam>& EntryParams) const;
    void AppendDevices(TArray<FSimSettingsEntry>& EntryRefs) const;
    FString AddDevice(const FString& VehicleName, const FString& DeviceName, int32 Code, TArray<FSimSettingParam> Params);
    bool CancelDevice(const FString& Name);
    void Forget(const FString& Name) { PendingEdits.Remove(Name); }
    int32 FindPendingDeviceIndex(const FString& DisplayName) const;
    int32 FindPendingDeviceIndex(const FString& VehicleName, const FString& DeviceName) const;
    const TArray<FPendingNewDevice>& Devices() const { return PendingNewDevices; }
    const TMap<FString, FSimPendingEntryEdit>& Edits() const { return PendingEdits; }

private:
    FString FilePath;
    TArray<FPendingNewDevice> PendingNewDevices;
    TMap<FString, FSimPendingEntryEdit> PendingEdits;
};
