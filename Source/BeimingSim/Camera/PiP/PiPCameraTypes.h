#pragma once

#include "CoreMinimal.h"

class AActor;
class USceneComponent;

/**
 * 画中画镜头条目：扫描世界得到的一个可观察镜头。
 * 覆盖三类来源（后续车辆/船等新增 Pawn 自动纳入，无需改代码）：
 *   - 无人机：AirSim 的 APIPCamera Actor（settings 相机，机身/云台视角）
 *   - 人物：ACharacter 上的 UCameraComponent（第一人称视角）
 *   - 其他：任意带 UCameraComponent 的 Pawn（自由观察相机等）
 */
struct FPiPCameraEntry
{
    /** 菜单显示名，如 "front_center"、"默认人物 · 视角" */
    FString DisplayName;

    /** 类别名（无人机/人物/其他），列表按类分组 */
    FString Category;

    /**
     * 画中画捕捉跟随的组件：挂接该组件（identity 相对变换）即继承镜头位姿，
     * 随机身/云台/人物移动自动跟随。无人机为 APIPCamera 根组件，
     * 人物/其他为 UCameraComponent 本身。
     */
    TWeakObjectPtr<USceneComponent> FollowComponent;

    /** 镜头归属的 Actor（弱引用，销毁后对应画中画窗口自动关闭） */
    TWeakObjectPtr<AActor> Owner;
};
