#pragma once

#include "CoreMinimal.h"

class UWorld;
struct FPiPCameraEntry;

/**
 * 画中画镜头扫描：把世界中所有"可观察的镜头"收集成条目列表。
 * 纯静态服务，无状态；菜单每次打开时重新扫描，天然覆盖
 * 机型热换装后的相机增减、新增的人物/车辆等场景变化。
 */
class FPiPCameraDiscovery
{
public:
    /** 扫描世界内全部镜头（无人机 APIPCamera + 各 Pawn 的 UCameraComponent） */
    static void DiscoverCameras(UWorld* World, TArray<FPiPCameraEntry>& OutEntries);

private:
    static void DiscoverDroneCameras(UWorld* World, TArray<FPiPCameraEntry>& OutEntries);
    static void DiscoverPawnCameras(UWorld* World, TArray<FPiPCameraEntry>& OutEntries);
};
