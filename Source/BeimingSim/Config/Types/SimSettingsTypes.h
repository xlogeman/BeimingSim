#pragma once

#include "CoreMinimal.h"

/**
 * settings.json 可编辑对象条目：从根到某个 json 对象的字段路径。
 * 覆盖根设置、任意顶层对象段（Wind/OriginGeopoint/TimeOfDay/Recording/
 * Annotation/CameraDefaults/PawnPaths…）、各载具、各载具相机、外部相机、
 * 全部传感器（DefaultSensors + 载具级）以及数组元素（外部相机 #i 等）。
 */
struct FSimSettingsEntry
{
    /**
     * 从根到目标对象的字段路径；数组元素用 "#<下标>" 表示
     * （如 ["Vehicles","MyDrone","Cameras","front"]、["ExternalCameras","#0"]；根设置为空）。
     */
    TArray<FString> Path;
    /** 面板显示名 */
    FString DisplayName;
    /** 传感器条目的 SensorType（AirLib SensorBase.hpp：1 气压计 2 IMU 3 GPS 4 磁力计 5 距离 6 Lidar 7 Echo 8 GPULidar 9 模板 10 UWB 11 WiFi）；1-4 为多旋翼必备传感器，不开放 Enabled 开关 */
    int32 SensorType = 0;
    /** settings.json 中尚不存在该定义（当前用内置默认），应用时自动创建 */
    bool bSynthetic = false;
    /** 载具相机条目（Vehicles.X.Cameras.Y）——面板为其注入 Enabled 开关与 FOV_Degrees 参数 */
    bool bCamera = false;
};

/** 条目内单个参数（键值对，值以字符串形式传递与展示） */
struct FSimSettingParam
{
    FString Key;
    FString RawValue;
    /** 0=布尔 1=数值 2=字符串 3=其他（只读展示，不写回） */
    int32 Type = 2;
};
