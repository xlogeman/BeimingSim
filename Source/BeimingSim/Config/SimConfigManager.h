#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Templates/UniquePtr.h"
#include "Config/Types/SimSettingsTypes.h"
#include "Config/Data/SimSettingsRepository.h"
#include "Config/Data/SimSettingsEntryService.h"
#include "Config/Data/SimSettingsDeviceService.h"
#include "SimConfigManager.generated.h"

class USimSettingsWidget;
class USimRebuildOverlay;

/**
 * 管理 settings.json 配置面板、保存和运行时应用。
 * 参数修改和新增设备由 FSimSettingsSaveService 在同一份草稿上校验并提交。
 * 已有设备的删除单独提交。写盘成功后尝试热生效，失败时回退到重建 SimMode。
 */
UCLASS()
class BEIMINGSIM_API ASimConfigManager : public AActor
{
    GENERATED_BODY()

public:
    ASimConfigManager();

    virtual void BeginPlay() override;

    /** 当前实际生效的 settings.json 路径（找不到返回空串） */
    FString GetSettingsFilePath() const;

    /**
     * 当前控制的机型在 settings 中的载具名（SimMode 中活动多旋翼 PawnSimApi 的
     * vehicle_name，热换装/热插拔即作用于它）。找不到 SimMode 时返回空串。
     */
    FString GetActiveVehicleName();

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

    /** 返回值表示是否已落盘。已落盘但运行时应用失败时，Error 给出提示。 */
    bool SaveEdits(class FSimSettingsEditSession& Session, FString& Error);

    /**
     * 删除一个设备条目（Entry 为面板当前选中的载具级传感器/相机条目）：
     * 确认删除后立即写盘并尝试热生效，不经过编辑暂存。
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

    bool IsSettingsPanelOpen() const;

    /** 编辑指定载具，热生效成功时通知调用方（包括即时删除设备）。 */
    void OpenSettingsPanel(const FString& PreferEntryName, FSimpleDelegate OnHotApplied = {});

    /** 收起 settings.json 配置面板（机型菜单关闭时联动调用，面板仅随菜单存在） */
    void CloseSettingsPanel();

private:
    void CreateWidgetInternal();
    /** 热生效失败时回退到重建 SimMode。 */
    bool ApplySavedSettingsHot();

    FSimpleDelegate OnSettingsHotApplied;
    TUniquePtr<FSimSettingsRepository> SettingsRepository;
    TUniquePtr<FSimSettingsEntryService> EntryProvider;
    TUniquePtr<FSimSettingsDeviceService> DeviceProvider;

    /** settings.json 专用配置面板（机型条目"设置"按钮呼出，屏幕居中） */
    UPROPERTY()
    TObjectPtr<USimSettingsWidget> SettingsWidget = nullptr;

    /** "正在重建仿真"转圈提示框（重建开始 Show，SimHUD 重建完成事件后自动淡出） */
    UPROPERTY()
    TObjectPtr<USimRebuildOverlay> RebuildOverlay = nullptr;

    FTimerHandle CreateWidgetTimer;
};
