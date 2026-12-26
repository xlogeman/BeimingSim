#pragma once

#include "CoreMinimal.h"
#include "Config/Types/SimSettingsTypes.h"

class FJsonObject;
class FSimSettingsRepository;

/**
 * settings.json 载具设备增删服务：向 Vehicles.<VehicleName>.Sensors/Cameras
 * 添加传感器/相机、重名预检、按保护规则删除（必备传感器 Enabled 强约束、bSynthetic 条目）。
 * 只负责单次落盘，生效由调用方统一热换装。
 * 读写文件时通过 FSimSettingsRepository，不直接访问 UI 或 World。
 */
class FSimSettingsDeviceService
{
public:
    // 仅修改调用方的草稿，失败时由调用方丢弃整份草稿。
    static bool StageAddVehicleSensor(const TSharedPtr<FJsonObject>& Root,
        const FString& VehicleName,
        const FString& SensorName, int32 SensorType, const TArray<FSimSettingParam>& Params);
    static bool StageAddVehicleCamera(const TSharedPtr<FJsonObject>& Root,
        const FString& VehicleName,
        const FString& CameraName, int32 ImageType, const TArray<FSimSettingParam>& Params);

    explicit FSimSettingsDeviceService(FSimSettingsRepository& InRepository) : Repository(InRepository) {}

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

private:
    FSimSettingsRepository& Repository;
};
