#pragma once

#include "CoreMinimal.h"
#include "DroneTypes.generated.h"

/** 当前被 PlayerController 操控的类别 */
enum class EControlCategory : uint8
{
    Drone,     // 无人机（AirSim 多旋翼）
    Character, // 人物（第三人称行走）
    Vehicle    // 车辆（预留）
};

/** 单条机型参数（名称 + 值），按数组顺序展示 */
USTRUCT(BlueprintType)
struct FDroneModelParam
{
    GENERATED_BODY()

    /** 参数名，如 "轴距"、"最大起飞重量" */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DroneSwitch")
    FString Name;

    /** 参数值，如 "450 mm"、"1.4 kg" */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DroneSwitch")
    FText Value;
};

/** 机型的介绍与参数（悬停预览弹窗内容） */
USTRUCT(BlueprintType)
struct FDroneModelInfo
{
    GENERATED_BODY()

    /** 机型介绍文字，留空则显示兜底文案 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DroneSwitch")
    FText Description;

    /** 参数列表，按数组顺序展示 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DroneSwitch")
    TArray<FDroneModelParam> Params;
};
