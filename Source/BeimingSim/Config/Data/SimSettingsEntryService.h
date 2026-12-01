#pragma once

#include "CoreMinimal.h"
#include "Config/Types/SimSettingsTypes.h"
#include "Dom/JsonObject.h"

class FSimSettingsRepository;

/**
 * settings.json 条目模型：把 JSON 展开为面板可编辑的条目/参数，并实现写回策略
 * （必备传感器 Enabled 强约束、相机 FOV 伪参数、可选 ClockSpeed）。
 * 读写文件时通过 FSimSettingsRepository，不直接访问 UI 或 World。
 */
class FSimSettingsEntryService
{
public:
    explicit FSimSettingsEntryService(FSimSettingsRepository& InRepository) : Repository(InRepository) {}

    void GetEntryList(TArray<FSimSettingsEntry>& OutEntries) const;
    void GetEntryParams(const FSimSettingsEntry& Entry, TArray<FSimSettingParam>& OutParams) const;
    /**
     * 写回某个条目的参数。bRecreateSimMode=false 时只落盘不重建（供面板批量写回
     * 多个条目后统一重建一次，避免逐条目重复重建 SimMode）
     */
    bool ApplyEntryParams(const FSimSettingsEntry& Entry, const TArray<FSimSettingParam>& Params,
        float ClockSpeed = -1.f, bool bRecreateSimMode = true);

    /**
     * 给载具添加一个新传感器设备：在 Vehicles.<VehicleName>.Sensors 下创建
     * <SensorName> 对象，按 SensorType 写入固定参数模板（Enabled + SensorType + 各类型核心字段），
     * 单次落盘并重建 SimMode。同名设备已存在时失败返回 false。
     */
    bool AddVehicleSensor(const FString& VehicleName, const FString& SensorName, int32 SensorType);

    /**
     * 给载具添加一个新相机设备（RGB/深度等）：在 Vehicles.<VehicleName>.Cameras 下创建
     * <CameraName> 对象（Enabled + 单个 CaptureSettings 场景项，ImageType 指定成像类型），
     * 单次落盘并重建 SimMode。同名相机已存在时失败返回 false。
     */
    bool AddVehicleCamera(const FString& VehicleName, const FString& CameraName, int32 ImageType);

    /** 传感器类型固定参数模板（Enabled/SensorType + 各类型核心字段，与 AirSim 默认值一致） */
    static void GetSensorDefaultParams(int32 SensorType, TArray<FSimSettingParam>& OutParams);

private:
    FSimSettingsRepository& Repository;
};
