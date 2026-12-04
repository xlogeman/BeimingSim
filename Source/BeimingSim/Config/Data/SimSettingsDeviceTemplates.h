#pragma once

#include "CoreMinimal.h"
#include "Config/Types/SimSettingsTypes.h"

/**
 * 设备默认参数模板（纯静态数据，无状态）：
 * 新增传感器/相机时面板按类型生成的默认参数行，以及各传感器类型的 AirSim 默认值表。
 * 与 FSimSettingsEntryService（条目模型/写回策略）、FSimSettingsDeviceService（设备增删）
 * 分离，可被 UI 与服务两侧独立复用。
 */
namespace FSimSettingsDeviceTemplates
{
    /**
     * 多旋翼飞行必不可少的传感器类型（AirLib SensorBase.hpp）：
     * 1 气压计 / 2 IMU / 3 GPS / 4 磁力计。
     * 缺一不可，不向用户开放 Enabled 开关（面板不显示，写回时强制为 true）。
     * 条目枚举/参数写回/默认模板三处共用同一策略。
     */
    inline bool IsEssentialSensorType(int32 SensorType)
    {
        return SensorType >= 1 && SensorType <= 4;
    }

    /** 传感器类型固定参数模板（Enabled/SensorType + 各类型核心字段，与 AirSim 默认值一致） */
    void GetSensorDefaultParams(int32 SensorType, TArray<FSimSettingParam>& OutParams);

    /** 按添加设备下拉框的设备编号取全部默认参数行（100+ 为相机：Enabled/ImageType(只读)/Width/Height/FOV） */
    void GetDeviceDefaultParams(int32 DeviceCode, TArray<FSimSettingParam>& OutParams);
}
