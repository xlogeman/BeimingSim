#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "MapSwitchService.generated.h"

/**
 * 地图流送切换服务（BEIMING）：流送子关卡方案——主关卡（SimMode/PlayerStart/
 * Switcher 等）常驻，地图内容在 L_ 子关卡里，切图 = 卸载旧子关卡 + 加载新子
 * 关卡，飞机/SimMode/API 全程不重建。
 *
 * 原先内联在 AControlTargetSwitcher 中（约占其 1/3 篇幅），地图不是操控目标，
 * 故拆出为独立子系统：持有两阶段异步状态机（卸载→加载）、当前地图跟踪值、
 * "进行中不叠加新请求"守卫；收尾时的菜单高亮与载具复位经回调/固定服务触发。
 * 由 AControlTargetSwitcher 以 UPROPERTY 持有保活（latent 回调需要 UObject）。
 */
UCLASS()
class BEIMINGSIM_API UMapSwitchService : public UObject
{
    GENERATED_BODY()

public:
    /** 注入扫描结果与配置（World 取自扫描时机的外部对象，这里由 Switcher 传入） */
    void Init(UWorld* InWorld, const TArray<FString>& InPackageNames,
        const TArray<FString>& InDisplayNames, bool bInResetVehiclesOnSwitch,
        TFunction<void(int32)> InHighlightMap, TFunction<void()> InResetVehicles);

    /** 与 MapDisplayNames 一一对应的菜单显示名（取包名末段） */
    const TArray<FString>& GetDisplayNames() const { return MapDisplayNames; }

    /**
     * 点击某地图条目：流送子关卡切换——卸载当前子关卡、加载目标子关卡，
     * 主关卡里的 SimMode/飞机/人物/车辆全程不销毁，API 服务不重启。
     * 返回 false 时已在屏显/日志说明原因（进行中/已在当前地图/未挂流送列表）。
     */
    bool RequestSwitch(int32 Index);

    /** 当前所在地图的菜单下标（优先跟踪值，回退扫描已加载子关卡；未命中返回 -1） */
    int32 GetCurrentMapIndex() const;

private:
    /** 加载 PendingMapIndex 指向的子关卡（异步，完成后回调 OnMapSublevelLoaded） */
    void LoadPendingMap();
    /** 扫描 MapPackageNames 中当前已加载的子关卡包名；无返回空串 */
    FString FindLoadedMapPackageName() const;
    static void ShowScreenMessage(const UObject* Context, int32 KeyOffset, float Duration,
        const FColor& Color, const FString& Message);

    /** 子关卡异步卸载完成回调（FLatentActionInfo）：继续加载目标子关卡 */
    UFUNCTION()
    void OnMapSublevelUnloaded(int32 Linkage, float Unused);
    /** 子关卡异步加载完成回调（FLatentActionInfo）：收尾（更新跟踪值/高亮/清提示） */
    UFUNCTION()
    void OnMapSublevelLoaded(int32 Linkage, float Unused);

    UPROPERTY()
    TWeakObjectPtr<UWorld> WorldPtr;

    /** 地图条目：子关卡包名（/Game/Maps/L_S42_Vertical），与 MapDisplayNames 一一对应 */
    UPROPERTY()
    TArray<FString> MapPackageNames;

    UPROPERTY()
    TArray<FString> MapDisplayNames;

    /** 当前已加载子关卡的包名（切换成功后更新；与 MapPackageNames 比对得菜单下标） */
    FString CurrentMapPackageName;
    /** 切换进行中标记：卸载/加载异步回调未收尾前忽略新的切图请求 */
    bool bMapSwitchInProgress = false;
    /** 切换进行中的目标条目下标（卸载→加载两个异步阶段间传递） */
    int32 PendingMapIndex = INDEX_NONE;
    /** 切图完成后是否把 AirSim 载具复位回各自初始出生点（经 InResetVehicles 回调） */
    bool bResetVehiclesOnSwitch = true;

    TFunction<void(int32)> HighlightMap;
    TFunction<void()> ResetVehicles;
};
