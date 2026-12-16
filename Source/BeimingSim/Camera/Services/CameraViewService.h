#pragma once

#include "CoreMinimal.h"

class ACarPawn;
class APIPCamera;
class APlayerController;
class UWorld;

/**
 * 视角恢复服务（BEIMING）：跨模块共享的"载具视角选取/恢复"策略。
 * 车载相机回退链（第三人称追尾 → 驾驶位 → 前中 → 后中）此前在
 * AControlTargetSwitcher（Tab 切上车）与 ABeimingSimPlayerController
 * （F9 退出自由视角切回车）各写一份，修改回退顺序必漏一处，统一收拢到此。
 */
class FCameraViewService
{
public:
    /**
     * 车辆视角相机：优先第三人称追尾，依次回退驾驶位/前中/后中车载相机；
     * 无任何相机返回 nullptr
     */
    static APIPCamera* FindCarViewCamera(ACarPawn* Car);

    /**
     * 恢复车辆视角：选中车载相机后 showToScreen 并设为 ViewTarget；
     * 车上没有任何相机时退回指向车辆本体
     */
    static void RestoreCarView(APlayerController* PC, ACarPawn* Car);
};
