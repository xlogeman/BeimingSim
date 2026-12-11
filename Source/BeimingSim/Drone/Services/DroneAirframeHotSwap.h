#pragma once

#include "CoreMinimal.h"

class UWorld;
class AFlyingPawn;

/**
 * 机型热换装服务（BEIMING patch，替代"换 settings 文件 + 重建 SimMode"的老路线）。
 *
 * 老路线每次切机型都要：停 RPC server → 销毁旧 SimMode → 重建 SimMode → 重置仿真，
 * 卡顿不可避免。新路线：SimMode 与 MultirotorPawnSimApi 永不销毁，切机型只在这一个
 * 载具上原地热替换三样东西——
 *   1. 物理参数（Mass/RotorCount/CT/CP...，PhysicsBody 原地重算）
 *   2. 传感器集（SensorCollection 热插拔）
 *   3. 相机/灯光（按稳定名复用重配，见 PawnSimApi::createCamerasFromSettings v3 注释）
 * 外观网格（机身+桨叶）仍由调用方用 FDroneAppearanceApplier 换装。
 * PX4 语义：各机型使用各自的 PX4 实例/连接参数，切换时主动 disconnect → 换装 →
 * 位姿重置回初始起飞点 → connect（与旧重建流程的"新 SimMode 全新连接 + 重置"等效）。
 *
 * 每个机型的完整配置来自 Documents/AirSim/settings_<机型>.json，切换时重新解析该
 * 文件并替换进 AirSimSettings::singleton().vehicles 的同名载具槽位——此后
 * PawnSimApi/MavLink API 等一切 getVehicleSetting() 的读取者自动指向新机型。
 */
class FDroneAirframeHotSwap
{
public:
    /**
     * Tab 菜单切机型：按机型显示名解析 settings_<机型>.json（不存在则回退
     * settings_drone.json）并热换装。同时把 HUD 的"生效 settings 文件"指向该机型
     * （后续配置面板编辑落到正确文件）。外观网格换装由调用方完成。
     *
     * @param ModelName 菜单显示名（X050/X100/X300/AirSim 等）
     * @return false 表示解析或换装失败（调用方不应换外观，保持原机型）
     */
    static bool SwapToModel(UWorld* World, const FString& ModelName);

    /**
     * 配置面板"保存"后的即时生效替代：重新解析当前生效 settings 文件并热换装。
     * 覆盖传感器开关/参数、PhysicsParams、相机配置的全部修改；全局段
     * （ViewMode/ClockType 等）仍需下次启动或手动重建 SimMode 生效。
     */
    static bool HotApplyActiveSettingsFile(UWorld* World);
};
