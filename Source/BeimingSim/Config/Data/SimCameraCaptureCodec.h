#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Config/Types/SimSettingsTypes.h"

/**
 * 相机伪参数（FOV_Degrees / Width / Height）与 CaptureSettings 的编解码（BEIMING）：
 * 面板把这三个字段以普通参数行展示/编辑，但它们不是相机对象的直接字段，
 * 而存于该相机 CaptureSettings 的场景元素中——读侧按回退链取值注入伪参数行，
 * 写侧把伪参数值应用回 CaptureSettings 全部元素。
 */
namespace SimCameraCaptureCodec
{
    /**
     * 回读：把 FOV_Degrees/Width/Height 伪参数行注入 InOutParams 头部。
     * 取值优先级：相机自身 CaptureSettings（ImageType 0 场景项）>
     * 相机自身任意 ImageType 元素（BEIMING fix：depth_cam 只有 ImageType 1，此前会
     * 直接跳到 CameraDefaults，面板永远显示 960x540/FOV90，看起来像参数被还原）>
     * CameraDefaults 场景项 > 默认值（FOV 90，分辨率 256x144）
     */
    void InjectPseudoParams(const TSharedPtr<FJsonObject>& CameraObj, const TSharedPtr<FJsonObject>& Root,
        TArray<FSimSettingParam>& InOutParams);

    /**
     * 写回前分流：相机条目的伪参数 → OutCaptureValues（key→数值），其余参数 →
     * OutRemaining（含 Type==3 只读项，由调用方过滤）；非相机条目全部进 OutRemaining。
     */
    void SplitParams(bool bCamera, const TArray<FSimSettingParam>& Params,
        TArray<FSimSettingParam>& OutRemaining, TMap<FString, double>& OutCaptureValues);

    /**
     * 写回：把伪参数值应用到相机对象 CaptureSettings 的全部元素（与运行时
     * setCameraFoV 对所有 ImageType 生效的语义一致）；相机尚无 CaptureSettings 时
     * 补建 ImageType 0 的场景元素（AirSim 无该配置时本就全用结构体默认值，
     * 因此新建条目只多出被编辑的有效字段）
     */
    void ApplyCaptureValues(const TMap<FString, double>& CaptureValues, FJsonObject& CameraObj);
}
