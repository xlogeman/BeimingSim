#pragma once

#include "CoreMinimal.h"
#include "Config/Types/SimSettingsTypes.h"
#include "Dom/JsonObject.h"

class FSimSettingsRepository;

/**
 * settings.json 条目模型：把 JSON 展开为面板可编辑的条目/参数，并实现写回策略
 * （必备传感器 Enabled 强约束、相机 FOV 伪参数）。只负责落盘，生效由调用方统一热换装。
 * 读写文件时通过 FSimSettingsRepository，不直接访问 UI 或 World。
 */
class FSimSettingsEntryService
{
public:
    explicit FSimSettingsEntryService(FSimSettingsRepository& InRepository) : Repository(InRepository) {}

    void GetEntryList(TArray<FSimSettingsEntry>& OutEntries) const;
    void GetEntryParams(const FSimSettingsEntry& Entry, TArray<FSimSettingParam>& OutParams) const;
    /**
     * 写回某个条目的参数（Type==3 的只读项自动跳过），自动备份 .bak。
     * 只落盘不生效，由调用方在全部条目写完后统一热换装。
     */
    bool ApplyEntryParams(const FSimSettingsEntry& Entry, const TArray<FSimSettingParam>& Params);

    /**
     * 给载具添加一个新传感器设备：在 Vehicles.<VehicleName>.Sensors 下创建
     * <SensorName> 对象，写入 Params 参数列表（UI 从类型默认模板生成全部参数行、
     * 用户改值后传入；Params 为空时回落固定默认模板），单次落盘（生效由调用方统一热换装）。
     * 同名设备已存在时失败返回 false。
     */
    bool AddVehicleSensor(const FString& VehicleName, const FString& SensorName,
        int32 SensorType, const TArray<FSimSettingParam>& Params = {});

    /**
     * 给载具添加一个新相机设备（RGB/深度等）：在 Vehicles.<VehicleName>.Cameras 下创建
     * <CameraName> 对象（Enabled + 单个 CaptureSettings 场景项）。Width/Height/FOV_Degrees
     * 取 Params 中同名键的值（缺省 256/144/90），单次落盘（生效由调用方统一热换装）。
     * 同名相机已存在时失败返回 false。
     */
    bool AddVehicleCamera(const FString& VehicleName, const FString& CameraName,
        int32 ImageType, const TArray<FSimSettingParam>& Params = {});

    /**
     * 删除一个设备条目：从 settings.json 中移除该对象（载具级 Sensors/Cameras 下的设备）。
     * 多旋翼必备传感器（气压计/IMU/GPS/磁力计，SensorType 1-4）与 bSynthetic 条目
     * （settings 中无定义、面板展示内置默认）拒绝删除。单次落盘，生效由调用方统一热换装。
     */
    bool RemoveVehicleDevice(const FSimSettingsEntry& Entry);

    /** 只校验不落盘：Entry 是否满足 RemoveVehicleDevice 的可删条件（UI 弹确认框前预检用） */
    bool CanRemoveVehicleDevice(const FSimSettingsEntry& Entry) const;

    /** 重名预检：DeviceName 是否已存在于载具的 Sensors/Cameras 段（添加设备暂存前防重名） */
    bool HasVehicleDevice(const FString& VehicleName, const FString& DeviceName) const;

    /** 传感器类型固定参数模板（Enabled/SensorType + 各类型核心字段，与 AirSim 默认值一致） */
    static void GetSensorDefaultParams(int32 SensorType, TArray<FSimSettingParam>& OutParams);

    /** 按添加设备下拉框的设备编号取全部默认参数行（100+ 为相机：Enabled/ImageType(只读)/Width/Height/FOV） */
    static void GetDeviceDefaultParams(int32 DeviceCode, TArray<FSimSettingParam>& OutParams);

private:
    FSimSettingsRepository& Repository;
};
