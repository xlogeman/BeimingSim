#pragma once

#include "CoreMinimal.h"

/** 当前被 PlayerController 操控的类别（无人机 / 人物 / 预留车辆） */
enum class EControlCategory : uint8
{
    Drone,
    Character,
    Vehicle
};
