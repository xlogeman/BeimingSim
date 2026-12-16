#pragma once

#include "CoreMinimal.h"

/**
 * 当前被 PlayerController 操控的类别（无人机 / 人物 / 车辆 / 地图页签）。
 * 枚举值同时是 Tab 菜单类别页签的下标约定（0=无人机 1=人物 2=车辆 3=地图），
 * UControlTargetSwitchWidget::SetCategory(EControlCategory) 直接按此值选页——
 * 页签映射契约收在此处，不再靠散落各处的魔法数字与注释。
 */
enum class EControlCategory : uint8
{
    Drone = 0,
    Character = 1,
    Vehicle = 2,
    Map = 3
};
