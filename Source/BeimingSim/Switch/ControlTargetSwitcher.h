#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Drone/Types/DroneTypes.h"
#include "Core/Types/ControlTypes.h"
#include "ControlTargetSwitcher.generated.h"

class ACameraPiPManager;
class AFlyingPawn;
class ACarPawn;
class APIPCamera;
class APawn;
class UCharacterInventoryWidget;
class UControlTargetSwitchWidget;
class UTexture;
class UTextureRenderTarget2D;
class USkeletalMesh;
class UAnimSequence;
class UBlendSpace;

/**
 * 机型热切换器：运行时按 Tab 呼出侧滑菜单，点击机型即可整体替换
 * 当前多旋翼 Pawn 的外观（机身 + 桨叶），飞控/物理/API 完全不受影响。
 * 由 BeimingSimGameMode 在 BeginPlay 自动生成，无需在关卡里摆放。
 *
 * 本类负责状态编排（UPROPERTY 保活、定时器、菜单绑定、Possession）；
 * 纯逻辑已拆到同目录服务：FSwitchTargetDiscovery（扫描、机型类推断）、
 * FDroneAppearanceApplier（换装）、FPawnThumbnailService（拍照）、
 * FThumbnailLifecycle（缩略图临时实例生命周期）、FCharacterSpawnService
 * （人物 Pawn 生成/出生点）、FSettingsFileSwitcher（配置切换）、
 * FCharacterAssetPrewarmer（人物资产预热）。
 *
 * 类别切换（BEIMING）：菜单顶部有类别页签（无人机 / 人物 / 车辆占位）。
 * 跨类别切换走 Possession 路线——所有 Pawn 常驻场景，只切换 PlayerController
 * 持有的对象，原对象不销毁：切到人物后无人机原地待命，地面站/外部 API 控制
 * 完全不受影响（与 F9 自由视角切换同一模式）；切回时恢复切入前的相机视图模式。
 * 无人机类别内部仍沿用外观换装（切机型时 SimMode 重建属 AirSim 配置生效机制）。
 *
 * 设计说明：
 * - 外观装配完全在内容浏览器的无人机蓝图里做（BP_X450 / BP_X300 / BP_X100 …），
 *   编辑器里随时打开蓝图即可看到装配效果；
 * - 切换时读取所选蓝图临时实例的组件配置（机身网格、桨叶网格、相对变换、可见性），
 *   原样套到正在飞的 Pawn 上；
 * - 菜单自动扫描 /Game/UAV 下所有 AFlyingPawn 子类蓝图，新增机型零代码。
 */
UCLASS()
class BEIMINGSIM_API AControlTargetSwitcher : public AActor
{
    GENERATED_BODY()

public:
    AControlTargetSwitcher();

    virtual void BeginPlay() override;

    /** 菜单是否处于展开状态（ESC 关闭逻辑用） */
    bool IsMenuOpen() const;

    /** 收起菜单（已收起时无操作）；settings.json 配置面板随 OnMenuToggled 联动收起 */
    void CloseMenu();

    /**
     * 镜头监视菜单（CameraPiPManager，V 键）开合联动：两菜单同位置互斥，
     * 人物操控态下按 Tab 菜单同一规则切换输入模式（展开显示光标，全部
     * 菜单收起后恢复鼠标捕获转视角）
     */
    void NotifyExternalMenuToggled(bool bOpen);

    /**
     * 机型切换路线开关（CVar beiming.HotSwapEnabled，默认 1）：
     *   1 = 机身热换装路线（默认）：原地替换物理参数/传感器/相机灯光，
     *       PX4 断开重连 + 位姿回起飞点，无卡顿；
     *   0 = 重建路线（回退手段）：换 settings 文件 + RecreateSimMode，
     *       排查热换装问题时用控制台临时切回。
     */
    static bool IsHotSwapEnabled();

    /** 自动扫描的根目录（递归），其中所有 AFlyingPawn 子类蓝图都会出现在菜单里 */
    UPROPERTY(EditAnywhere, Category = "DroneSwitch")
    FString ScanPath = TEXT("/Game/UAV");

    /**
     * 按菜单显示名切换无人机外观与机型跟踪（不切 settings 文件、不重建 SimMode）。
     * 供配置面板"保存并重建"联动调用：面板编辑某机型配置并重建后，外观同步切到
     * 该机型，符合"在调什么机型、重建后就是什么机型"的使用习惯。
     * 名称未命中菜单机型时返回 false；名称即当前机型时不做任何事（返回 true）。
     */
    bool ApplyModelAppearance(const FString& ModelName);

    /** AirSim 自带的默认四旋翼蓝图（插件内容），菜单固定排在第一项 */
    UPROPERTY(EditAnywhere, Category = "DroneSwitch")
    FString DefaultPawnBlueprintPath = TEXT("/AirSim/Blueprints/BP_FlyingPawn.BP_FlyingPawn");

    /** AirSim 默认机型在菜单里的显示名 */
    UPROPERTY(EditAnywhere, Category = "DroneSwitch")
    FString DefaultModelName = TEXT("AirSim");

    /**
     * 各机型的介绍与参数（悬停菜单条目时弹出大图预览展示）。
     * 键为菜单显示名（如 "AirSim"、"X450"，即蓝图资产名去掉 BP_ 前缀）。
     * 未配置的机型显示兜底文案。
     */
    UPROPERTY(EditAnywhere, Category = "DroneSwitch")
    TMap<FString, FDroneModelInfo> ModelInfos;

    /** 人物类别第 0 项固定为自研 C++ 人物（无需蓝图即可用，见 Character/BeimingCharacter.h） */
    UPROPERTY(EditAnywhere, Category = "DroneSwitch")
    FString CharacterClassPath = TEXT("/Script/BeimingSim.BeimingCharacter");

    /** 人物类别第 0 项的显示名 */
    UPROPERTY(EditAnywhere, Category = "DroneSwitch")
    FString CharacterDisplayName = TEXT("默认人物");

    /**
     * 额外固定列出的 C++ 角色类（路径格式同 CharacterClassPath，如 /Script/BeimingSim.SciFiBeastCharacter）。
     * 排在默认人物之后、扫描到的蓝图人物之前；新增纯 C++ 角色在此登记即可，无需改扫描逻辑。
     */
    UPROPERTY(EditAnywhere, Category = "DroneSwitch")
    TArray<FString> ExtraCharacterClasses;

    /** 与 ExtraCharacterClasses 一一对应的菜单显示名 */
    UPROPERTY(EditAnywhere, Category = "DroneSwitch")
    TArray<FString> ExtraCharacterDisplayNames;

    /** 人物蓝图扫描根目录（递归），其中所有 ACharacter 子类蓝图都会出现在菜单里 */
    UPROPERTY(EditAnywhere, Category = "DroneSwitch")
    FString CharacterScanPath = TEXT("/Game/Characters");

    /**
     * 车辆类别（BEIMING patch：混合载具）：固定菜单条目。
     * 点击时先看 Documents/AirSim/settings_<VehicleSettingsKey>.json 是否存在：
     * 存在则解析其中的 Vehicles.<VehicleSpawnName> 条目并注入 AirSim settings
     * 单例（无 SimMode 重建、无卡顿），车辆传感器/相机随文件生效；不存在或解析
     * 失败时 createVehicleAtRuntime 用默认配置现场生成。然后 Possession
     * 切换操控；无人机/地面站控制不受影响（与人物切换同一模式）。
     * 注意：修改 settings_car.json 后需重进游戏（或先以无车状态重切）才能生效。
     */
    UPROPERTY(EditAnywhere, Category = "DroneSwitch")
    FString VehicleDisplayName = TEXT("AirSim Car");

    /** 运行时生成的车辆载具名（settings/RPC API 中的 vehicle_name） */
    UPROPERTY(EditAnywhere, Category = "DroneSwitch")
    FString VehicleSpawnName = TEXT("BeimingCar1");

    /** 车辆类别专属配置名：settings_<此名>.json（即 settings_car.json）存在时点击车辆即切换该文件 */
    UPROPERTY(EditAnywhere, Category = "DroneSwitch")
    FString VehicleSettingsKey = TEXT("car");

    /**
     * 地图扫描根目录（递归），其中关卡名以 SublevelPrefix（默认 "L_"）开头的
     * 关卡（.umap）都会出现在地图页签里，主关卡/其它关卡不收。
     * 流送子关卡方案：主关卡（GameDefaultMap，如 /Game/Maps/TestMap）常驻，
     * SimMode/PlayerStart/Switcher 等全部放在主关卡，地图内容在 L_ 子关卡里，
     * 切图 = 卸载旧子关卡 + 加载新子关卡，飞机/SimMode/API 全程不重建。
     * L_ 子关卡必须挂到主关卡的"关卡"流送列表里才能被切到。
     */
    UPROPERTY(EditAnywhere, Category = "DroneSwitch")
    FString MapScanPath = TEXT("/Game/Maps");

    /** 子关卡命名约定前缀：只有以此开头的关卡会出现在地图菜单（主关卡排除在外） */
    UPROPERTY(EditAnywhere, Category = "DroneSwitch")
    FString SublevelPrefix = TEXT("L_");

    /**
     * 切图完成后是否把 AirSim 载具（无人机/车）复位回各自初始出生点。
     * 新地图地形高度与旧图无关，不复位的话飞机可能悬在空中或埋进地形
     */
    UPROPERTY(EditAnywhere, Category = "DroneSwitch")
    bool bResetVehiclesOnMapSwitch = true;

private:
    void CreateWidgetInternal();
    void BindTabKey();
    void ToggleMenu();
    /** 惰性查找镜头监视器（同帧由 GameMode 生成，必然存在） */
    ACameraPiPManager* FindPiPManager();
    /** 镜头监视菜单是否展开（互斥联动与输入模式恢复判断用） */
    bool IsPiPMenuOpen() const;
    /** 切到人物操控：Possession 换对象，无人机不销毁、地面站控制不受影响 */
    void SwitchToCharacter(int32 Index);
    /** 切到车辆操控：settings_car.json 有车条目则注入单例后生成（无重建），否则默认配置生成，再 Possession */
    void SwitchToVehicle();
    /** 解析 settings_<VehicleSettingsKey>.json 的车辆条目并注入 AirSim settings 单例（文件/条目缺失返回 false） */
    bool ApplyCarSettingsFromFile();
    /** 找车（无则通过 SimMode createVehicleAtRuntime 生成），失败返回 false */
    bool EnsureCarPawn(ACarPawn*& OutCar);
    /** Possession 接管车辆 + 车载相机 ViewTarget + 输入模式 + 菜单高亮（EnsureCarPawn 成功后调用） */
    void PossessVehicle(ACarPawn* Car);
    /** 切回无人机操控：恢复切入前的 CameraDirector 视图模式与载具输入态 */
    void SwitchToDrone();
    UFUNCTION()
    void OnCharacterPicked(int32 Index);
    UFUNCTION()
    void OnVehiclePicked(int32 Index);
    /**
     * 点击某地图条目：流送子关卡切换——卸载当前子关卡、加载目标子关卡，
     * 主关卡里的 SimMode/飞机/人物/车辆全程不销毁，API 服务不重启
     */
    UFUNCTION()
    void OnMapPicked(int32 Index);
    /** 子关卡异步卸载完成回调（FLatentActionInfo）：继续加载目标子关卡 */
    UFUNCTION()
    void OnMapSublevelUnloaded(int32 Linkage, float Unused);
    /** 子关卡异步加载完成回调（FLatentActionInfo）：收尾（更新跟踪值/高亮/清提示） */
    UFUNCTION()
    void OnMapSublevelLoaded(int32 Linkage, float Unused);
    /** 场景中第一辆 ACarPawn（无则 nullptr）；SimMode 延迟生成时可能尚未就绪 */
    ACarPawn* FindCarPawn() const;
    /** 车辆视角相机：优先驾驶位，回退前中/后中；无任何相机返回 nullptr */
    APIPCamera* GetCarViewCamera(ACarPawn* Car) const;
    /** 同步初始选中态；无人机 Pawn 由 AirSim SimMode 延迟生成，未就绪时定时重试 */
    void SyncInitialSelection();
    /** 当前所在地图的菜单下标（优先跟踪值，回退扫描已加载子关卡；未命中返回 -1） */
    int32 GetCurrentMapIndex() const;
    /** 扫描 MapPackageNames 中当前已加载的子关卡包名；无返回空串 */
    FString FindLoadedMapPackageName() const;
    /** 加载 PendingMapIndex 指向的子关卡（异步，完成后回调 OnMapSublevelLoaded） */
    void LoadPendingMap();
    /** 把全部 AirSim 载具（无人机/车）复位回各自初始出生点（暂停物理执行，与热换装同套路） */
    void ResetVehiclesToSpawn();
    /** 为每个机型生成 3D 预览缩略图并更新菜单（BeginPlay 后延迟调用） */
    void GenerateThumbnails();
    /** 缩略图阶段 2：等一拍后逐个拍照并销毁临时实例 */
    void CapturePendingThumbnails();
    AFlyingPawn* FindDronePawn() const;
    /** 获取当前机型对应的菜单下标（显式跟踪 CurrentModelIndex；未同步时返回 -1） */
    int32 GetCurrentModelIndex() const;

    UFUNCTION()
    void ApplyModel(int32 Index);

    /**
     * 某机型条目行尾"设置"按钮：保持菜单展开并唤出居中的仿真配置面板，
     * 面板自动选中该机型对应的载具 settings 条目（按菜单显示名匹配）
     */
    UFUNCTION()
    void OpenSettingsPanel(int32 ModelIndex);

    /** 菜单收起时联动关闭 settings.json 配置面板（面板仅随菜单存在） */
    UFUNCTION()
    void OnMenuToggled(bool bOpen);

    /** 某人物条目行尾"背包"按钮：唤出该角色的装备/背包面板（保持菜单展开） */
    UFUNCTION()
    void OnCharacterInventoryRequested(int32 Index);

    /** 关闭装备/背包面板（ESC / 菜单收起联动） */
    void CloseInventoryPanel();

    UPROPERTY()
    UControlTargetSwitchWidget* MenuWidget = nullptr;

    /** 镜头监视器（互斥联动用，惰性查找后缓存） */
    UPROPERTY()
    TObjectPtr<ACameraPiPManager> PiPManagerRef = nullptr;

    /** 人物装备/背包面板（首次点击背包按钮时创建，之后复用） */
    UPROPERTY()
    TObjectPtr<UCharacterInventoryWidget> InventoryWidget = nullptr;

    /**
     * 扫描结果：可用的无人机蓝图"生成的类"（第 0 项固定为 AirSim 默认机型）。
     * 注意存的是 *_C 类而非 UBlueprint——UBlueprint 是编辑器专用类型，
     * 打包版蓝图资产里只有生成的类，直接存类才能在打包版正常加载与切换。
     */
    UPROPERTY()
    TArray<TSoftClassPtr<AFlyingPawn>> DiscoveredClasses;

    /** 与 DiscoveredClasses 一一对应的菜单显示名 */
    UPROPERTY()
    TArray<FString> DisplayNames;

    /** 与 DiscoveredClasses 一一对应的 3D 预览缩略图（可能为空） */
    UPROPERTY(Transient)
    TArray<TObjectPtr<UTexture>> ModelThumbnails;

    /** 缩略图阶段 1 生成的临时机型实例，阶段 2 拍照后销毁 */
    UPROPERTY(Transient)
    TArray<TObjectPtr<AActor>> TempInstances;

    /**
     * 人物条目：可切换的人物类（与 CharacterNames / SpawnedCharacters 一一对应）。
     * 第 0 项为 CharacterClassPath 指向的自研 C++ 人物，其后是 ExtraCharacterClasses
     * 登记的 C++ 角色，最后为 CharacterScanPath 扫描到的 ACharacter 子类蓝图。
     */
    UPROPERTY()
    TArray<TSoftClassPtr<APawn>> CharacterClasses;

    /** 与 CharacterClasses 一一对应的显示名 */
    UPROPERTY()
    TArray<FString> CharacterNames;

    /** 地图条目：子关卡包名（/Game/Maps/L_S42_Vertical），与 MapDisplayNames 一一对应 */
    UPROPERTY()
    TArray<FString> MapPackageNames;

    /** 与 MapPackageNames 一一对应的菜单显示名（取包名末段） */
    UPROPERTY()
    TArray<FString> MapDisplayNames;

    /** 当前已加载子关卡的包名（切换成功后更新；与 MapPackageNames 比对得菜单下标） */
    FString CurrentMapPackageName;
    /** 切换进行中标记：卸载/加载异步回调未收尾前忽略新的切图请求 */
    bool bMapSwitchInProgress = false;
    /** 切换进行中的目标条目下标（卸载→加载两个异步阶段间传递） */
    int32 PendingMapIndex = INDEX_NONE;

    /** 与 CharacterClasses 一一对应：已生成并常驻的人物 Pawn（跨类别切换保留，不销毁） */
    UPROPERTY(Transient)
    TArray<TObjectPtr<APawn>> SpawnedCharacters;

    /** 缩略图阶段生成的人物临时实例（与 CharacterClasses 一一对应，拍照后销毁） */
    UPROPERTY(Transient)
    TArray<TObjectPtr<AActor>> CharTempInstances;

    /** 与 CharacterClasses 一一对应的人物 3D 预览缩略图（背包面板预览复用，可能为空） */
    UPROPERTY(Transient)
    TArray<TObjectPtr<UTexture>> CharacterThumbnails;

    // 人物资产预热的硬引用（UPROPERTY 引用阻止 GC）：资产被回收后首次切人物
    // 会整链同步重载（蓝图类/网格/动画），游戏线程卡顿可达数秒，足以令地面站
    // 全体 RPC 同时超时断连 → 云台误复位。蓝图人物的外观由蓝图类硬引用
    // （钉住类即钉住外观）；C++ 默认人物的外观走软引用，由预热步骤
    // 单独加载并钉住（与 CharacterClasses 一一对应之外的资产按加载结果平铺）
    UPROPERTY(Transient)
    TArray<TObjectPtr<UClass>> PrewarmedClasses;

    UPROPERTY(Transient)
    TArray<TObjectPtr<USkeletalMesh>> PrewarmedMeshes;

    /** 裸动画角色的动画资产硬引用（SciFiBeast 等，无 AnimBP 时由混合空间播放） */
    UPROPERTY(Transient)
    TArray<TObjectPtr<UAnimSequence>> PrewarmedAnims;

    /** 移动混合空间资产硬引用，防首次切换时 GC 回收导致卡顿 */
    UPROPERTY(Transient)
    TArray<TObjectPtr<UBlendSpace>> PrewarmedBlendSpaces;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UClass>> PrewarmedAnimClasses;

    /** 当前被操控的类别 */
    EControlCategory ActiveCategory = EControlCategory::Drone;
    /** 人物类别当前选中的条目下标 */
    int32 ActiveCharIndex = 0;

    /** 切到车辆时作为 ViewTarget 的车载相机；切走时关掉其屏幕显示 */
    UPROPERTY(Transient)
    TObjectPtr<APIPCamera> VehicleViewCamera = nullptr;

    /** 车辆条目缩略图拍照用的临时实例（生成→延迟一拍→拍照→销毁） */
    UPROPERTY(Transient)
    TObjectPtr<AActor> CarTempInstance = nullptr;

    FTimerHandle TabBindRetryTimer;
    FTimerHandle ThumbnailTimer;
    FTimerHandle SyncSelectionTimer;
    /** 切换机型配置文件重建 SimMode 后，延迟执行整体重置（重建本身延迟一帧完成） */
    FTimerHandle ModelSettingsResetTimer;
    /** 初始选中态是否已同步完成（完成后不再重试/兜底） */
    bool bInitialSelectionSynced = false;
    int32 SyncSelectionAttempts = 0;
    /** 同步重试上限（0.5s 一次，共 10s） */
    static constexpr int32 MaxSyncAttempts = 20;
    /** 当前机型菜单下标（显式跟踪）。外观切换只换网格/材质不换 Pawn 类，而其它机型
     *  蓝图派生自默认机型蓝图，用 IsChildOf 推断会把任何 Pawn 都判成第 0 项（默认），
     *  导致"重复选择当前机型"早退、永远切不回默认机型——初始同步推断一次，
     *  之后由 ApplyModel 维护 */
    int32 CurrentModelIndex = INDEX_NONE;
};
