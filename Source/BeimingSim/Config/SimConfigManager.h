#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Templates/UniquePtr.h"
#include "Config/Types/SimSettingsTypes.h"
#include "World/Environment/SimEnvironmentController.h"
#include "Config/Data/SimSettingsRepository.h"
#include "Config/Data/SimSettingsEntryService.h"
#include "Config/Data/SimSettingsDeviceService.h"
#include "SimConfigManager.generated.h"

class USimEnvironmentWidget;
class USimSettingsWidget;
class USimRebuildOverlay;

/**
 * 仿真配置管理器：管理两个配置面板，把面板配置落到 AirSim 运行时 API 或 settings.json。
 * 由 BeimingSimGameMode 在 BeginPlay 自动生成，无需在关卡中摆放。
 *
 * 本类只做面板生命周期、按键绑定与调用转发；具体实现分在三个服务里：
 * - FSimEnvironmentController：天气/风/暂停/时间预设的运行时 setter（通道 A，即时生效）；
 * - FSimSettingsRepository：settings.json 路径、JSON 解析/写回、SimMode 重建；
 * - FSimSettingsEntryService：条目枚举、参数读写策略（必备传感器 Enabled 强约束、相机 FOV）；
 * - FSimSettingsDeviceService：载具设备增删（传感器/相机的落盘写入与删除保护规则）。
 *
 * 两个面板与两条生效通道：
 * - USimEnvironmentWidget（O 键呼出）：环境调整——天气/风/暂停/时间模拟
 *   即时生效（UWeatherLib 与 ASimModeBase 的运行时 setter）；
 * - USimSettingsWidget（机型菜单各条目"设置"按钮呼出，屏幕居中）：settings.json 对象级编辑
 *   ——写回文件 → FDroneAirframeHotSwap::HotApplyActiveSettingsFile 原地热换装
 *   生效（设备热插拔，无卡顿）；热生效失败回退 ASimHUD::RecreateSimMode() 重建路线。
 *   各载具相机条目支持 FOV 编辑（相机参数归属相机条目）。
 */
UCLASS()
class BEIMINGSIM_API ASimConfigManager : public AActor
{
    GENERATED_BODY()

public:
    ASimConfigManager();

    virtual void BeginPlay() override;

    /** 即时应用：天气/风（NED m/s）/暂停（不重建 SimMode）。相机 FOV 走 settings.json 相机条目编辑 */
    void ApplyLive(bool bWeatherEnabled, float Rain, float Snow, float Dust, float Fog,
        const FVector& WindNed, bool bPaused);

    /** 时间模拟预设：0 清晨 06:30 / 1 正午 12:00 / 2 黄昏 18:30 / 3 夜晚 22:00 / 其它=关闭 */
    void ApplyTimeOfDay(int32 PresetIndex);

    /** 当前实际生效的 settings.json 路径（找不到返回空串） */
    FString GetSettingsFilePath() const;

    /**
     * 当前控制的机型在 settings 中的载具名（SimMode 中活动多旋翼 PawnSimApi 的
     * vehicle_name，热换装/热插拔即作用于它）。找不到 SimMode 时返回空串。
     */
    FString GetActiveVehicleName();

    // ---- settings.json 对象编辑（通道 B：写回 settings.json → 原地重建 SimMode 生效）----

    /**
     * 列出 settings.json 中全部可编辑对象条目：根设置、顶层对象段、数组元素、
     * 各载具、载具相机、全部传感器（DefaultSensors + 各载具 Sensors）。
     * 传感器完全未定义时合成多旋翼默认四件套（bSynthetic=true），应用时自动落盘。
     */
    void GetEntryList(TArray<FSimSettingsEntry>& OutEntries) const;

    /**
     * 读取某个条目对象的全部键值对（标量可编辑；对象/数组复合值只读展示）。
     * 必备传感器（气压计/IMU/GPS/磁力计）不返回 Enabled 行（面板无开关）。
     */
    void GetEntryParams(const FSimSettingsEntry& Entry, TArray<FSimSettingParam>& OutParams) const;

    /**
     * 写回某个条目的参数（只落盘不生效），成功后联动把外观切到面板关联机型；
     * 生效由调用方调 ApplySavedSettingsHot 统一热换装。
     * 必备传感器的 Enabled 强制为 true（历史配置为 false 时一并纠正，且不接受写回）。
     */
    bool ApplyEntryParams(const FSimSettingsEntry& Entry, const TArray<FSimSettingParam>& Params);

    /**
     * 保存后的统一生效入口：调 FDroneAirframeHotSwap::HotApplyActiveSettingsFile 重新解析
     * 当前生效 settings 文件并原地热换装（设备热插拔/参数更新/相机刷新，无卡顿）。
     * 热生效失败（如未找到多旋翼 SimApi）时回退重建 SimMode 路线（转圈提示 → RecreateSimMode）。
     * 成功后联动把外观切到面板关联机型。
     */
    bool ApplySavedSettingsHot();

    /**
     * 给载具添加新设备（传感器）：Params 为面板"添加设备"选项卡收集的参数列表
     * （空时用类型默认模板），写入落盘后 ApplySavedSettingsHot 热生效。
     * 同名设备已存在时返回 false。
     */
    bool AddVehicleSensor(const FString& VehicleName, const FString& SensorName,
        int32 SensorType, const TArray<FSimSettingParam>& Params = {}, bool bHotApply = true);

    /**
     * 给载具添加新相机设备（RGB/深度等，ImageType 指定成像类型）：Params 携带
     * 位姿与 Width/Height/FOV_Degrees（缺省 0/256/144/90），落盘后 ApplySavedSettingsHot 热生效。
     * 同名相机已存在时返回 false。
     */
    bool AddVehicleCamera(const FString& VehicleName, const FString& CameraName,
        int32 ImageType, const TArray<FSimSettingParam>& Params = {}, bool bHotApply = true);

    /**
     * 删除一个设备条目（Entry 为面板当前选中的载具级传感器/相机条目）：
     * EntryProvider 落盘后 ApplySavedSettingsHot 热生效。
     * 必备传感器（气压计/IMU/GPS/磁力计）与内置默认（bSynthetic）条目拒绝删除。
     */
    bool RemoveVehicleDevice(const FSimSettingsEntry& Entry);

    /** 只校验不落盘：Entry 是否满足可删条件（UI 弹确认框前预检用） */
    bool CanRemoveVehicleDevice(const FSimSettingsEntry& Entry) const;

    /** 重名预检：DeviceName 是否已存在于载具的 Sensors/Cameras 段（添加设备暂存前防重名） */
    bool HasVehicleDevice(const FString& VehicleName, const FString& DeviceName) const;

    /**
     * 重建开始提示：显示居中的"正在重建仿真"转圈提示框（重建期间游戏线程会卡顿）。
     * SimHUD 重建完成（成功或失败）后提示框自动淡出（事件绑定见 CreateWidgetInternal）。
     * 机型切换重建路线与配置面板保存热生效失败的回退重建均调用此入口
     */
    UFUNCTION()
    void BeginRebuildNotify();

    /**
     * 展开/收起环境配置面板（O 键，USimEnvironmentWidget：天气/风/时间/暂停）。
     */
    UFUNCTION()
    void TogglePanel();

    /** 环境面板或 settings.json 面板是否任一处于展开态（ESC 主菜单等按键协调用） */
    bool IsAnyPanelOpen() const;

    /**
     * 展开 settings.json 配置面板（机型菜单内各条目"设置"按钮走此入口）。
     * PreferEntryName 非空时面板自动选中同名条目（该机型对应的载具配置）；未命中保持当前选中。
     */
    void OpenSettingsPanel(const FString& PreferEntryName = TEXT(""));

    /** 收起 settings.json 配置面板（机型菜单关闭时联动调用，面板仅随菜单存在） */
    void CloseSettingsPanel();

    /**
     * 配置保存落盘并收起面板后的联动收口：收起 Tab 机型菜单（面板与菜单同开同关）。
     * 与 ApplyPendingModelAppearance 同属配置↔菜单的协调职责，收在管理器层，
     * UI Widget 不直接操控 Switch 模块的 Actor
     */
    void CloseSwitcherMenu();

private:
    void CreateWidgetInternal();
    void BindOpenKey();
    /** O 键绑定入口（BindKey 要求无参函数）：无参切换配置面板 */
    UFUNCTION()
    void TogglePanelFromKey();

    /**
     * 写回并重建成功后，联动把无人机外观切到面板对应的机型
     * （"在调什么机型、重建后就是什么机型"）；无机型关联时不做任何事
     */
    void ApplyPendingModelAppearance();

    /** ESC：收起本管理器中所有处于展开状态的面板（settings.json 面板 + 环境面板） */
    void OnEscapePressed();

    // 四个服务只依赖同一个 World / settings 文件，随 Actor 一起销毁
    TUniquePtr<FSimEnvironmentController> EnvironmentController;
    TUniquePtr<FSimSettingsRepository> SettingsRepository;
    TUniquePtr<FSimSettingsEntryService> EntryProvider;
    TUniquePtr<FSimSettingsDeviceService> DeviceProvider;

    UPROPERTY()
    TObjectPtr<USimEnvironmentWidget> PanelWidget = nullptr;

    /** settings.json 专用配置面板（机型条目"设置"按钮呼出，屏幕居中） */
    UPROPERTY()
    TObjectPtr<USimSettingsWidget> SettingsWidget = nullptr;

    /** "正在重建仿真"转圈提示框（重建开始 Show，SimHUD 重建完成事件后自动淡出） */
    UPROPERTY()
    TObjectPtr<USimRebuildOverlay> RebuildOverlay = nullptr;

    FTimerHandle CreateWidgetTimer;
    FTimerHandle BindRetryTimer;

    /**
     * 当前 settings 面板关联的机型名（机型条目"设置"按钮呼出时记录，即菜单显示名）。
     * 面板写回重建成功后据此联动切换外观与机型跟踪（见 ApplyPendingModelAppearance）
     */
    FString PendingSettingsModelName;
};
