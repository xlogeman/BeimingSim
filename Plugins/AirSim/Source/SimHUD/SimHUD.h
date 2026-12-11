#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "SimHUDWidget.h"
#include "SimMode/SimModeBase.h"
#include "PIPCamera.h"
#include "api/ApiServerBase.hpp"
#include "TimerManager.h"
#include <memory>
#include "SimHUD.generated.h"

UENUM(BlueprintType)
enum class ESimulatorMode : uint8
{
    SIM_MODE_HIL UMETA(DisplayName = "Hardware-in-loop")
};

// BEIMING patch: SimMode 重建完成事件（true=重建成功 false=重建失败），
// 供游戏侧 UI（如"正在重建"转圈提示框）感知重建真正结束再收尾
DECLARE_MULTICAST_DELEGATE_OneParam(FOnSimModeRecreatedNative, bool /*bSuccess*/);

UCLASS()
class AIRSIM_API ASimHUD : public AHUD
{
    GENERATED_BODY()

public:
    typedef msr::airlib::ImageCaptureBase::ImageType ImageType;
    typedef msr::airlib::AirSimSettings AirSimSettings;

    /** BEIMING patch: 重建完成事件（recreateSimModeInternal 末尾广播，成功失败都会通知） */
    FOnSimModeRecreatedNative OnSimModeRecreated;

public:
    void inputEventToggleRecording();
    void inputEventToggleReport();
    void inputEventToggleHelp();
    void inputEventToggleTrace();
    void inputEventToggleSubwindow0();
    void inputEventToggleSubwindow1();
    void inputEventToggleSubwindow2();
    void inputEventToggleAll();

    // BEIMING patch: 运行时重建 SimMode（供游戏内配置面板调用）。
    // 销毁当前 SimMode 与 API server，重读 settings.json，再按 BeginPlay 的
    // 相同顺序重建 SimMode 并重启 API server。重建延迟到下一帧执行，
    // 以确保旧 SimMode 的 EndPlay 清理（车辆/传感器/物理世界）彻底完成。
    void RecreateSimMode();
    // BEIMING patch: 返回当前实际生效的 settings.json 完整路径
    // （查找顺序与 getSettingsText 一致：命令行 → 可执行文件目录 → LaunchDir → 文档目录）
    FString getSettingsFilePath() const;
    // BEIMING patch: 类别/机型级配置文件。默认 "settings_drone.json"（无人机默认配置）；
    // 机型切换/车辆切换时覆盖为 "settings_<机型>.json" / "settings_car.json"（放在同一目录），
    // getSettingsText / getSettingsFilePath 均以它为文件名按原查找顺序定位（命令行 -settings= 仍最高优先）
    FString ActiveSettingsFileName = TEXT("settings_drone.json");
    const FString& GetActiveSettingsFileName() const { return ActiveSettingsFileName; }
    /** BEIMING patch: 切换生效的 settings 文件并原地重建 SimMode（重读文件、重启 API server） */
    void SetSettingsFileAndRecreate(const FString& FileName);
    /**
     * BEIMING patch: 仅覆盖"生效文件名"，不重建 SimMode。
     * 供配置面板打开前把编辑目标指向目标机型的 settings 文件——
     * 面板读写（getSettingsFilePath）与之后的"保存并重建"均以此为生效文件；
     * 实际 SimMode 重建延迟到保存时（或下次机型切换）发生。
     */
    void SetActiveSettingsFileName(const FString& FileName);

    // BEIMING patch: 初始起飞位姿记录与恢复。
    // 重建 SimMode 时旧无人机 Pawn 不会被销毁（EndPlay 只清 spawned_actors_ 数组），
    // 新 SimMode 会复用它并把"当时的当前位置"当作 NED 原点与初始起飞点，
    // 导致机型切换后无人机在当前位置原地重生。这里在首次启动时记录各载具
    // Pawn 的初始位姿，重建第二阶段（旧 SimMode 已销毁、新 SimMode 尚未创建）
    // 先把所有载具 Pawn 传送回初始位姿，使新 SimMode 以初始位置为原点/起飞点。
    void CaptureInitialVehiclePoses();
    void RestoreVehiclesToInitialPoses();

    ASimHUD();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void Tick(float DeltaSeconds) override;

protected:
    virtual void setupInputBindings();
    void toggleRecordHandler();
    void updateWidgetSubwindowVisibility();
    bool isWidgetSubwindowVisible(int window_index);
    void toggleSubwindowVisibility(int window_index);

private:
    void initializeSubWindows();
    void createSimMode();
    void initializeSettings();
    void setUnrealEngineSettings();
    void loadLevel();
    void createMainWidget();
    /** 重建 SimMode 的第二阶段（RecreateSimMode 延迟一帧后调用） */
    void recreateSimModeInternal();
    const std::vector<AirSimSettings::SubwindowSetting>& getSubWindowSettings() const;
    std::vector<AirSimSettings::SubwindowSetting>& getSubWindowSettings();

    bool getSettingsText(std::string& settingsText);
    bool getSettingsTextFromCommandLine(std::string& settingsText);
    bool readSettingsTextFromFile(const FString& fileName, std::string& settingsText);
    std::string getSimModeFromUser();

    static FString getLaunchPath(const std::string& filename);

private:
    typedef common_utils::Utils Utils;
    UClass* widget_class_;

    UPROPERTY()
    USimHUDWidget* widget_;
    UPROPERTY()
    ASimModeBase* simmode_;

    APIPCamera* subwindow_cameras_[AirSimSettings::kSubwindowCount];
    bool map_changed_;
    // BEIMING patch: 重建流程第二阶段（销毁旧 SimMode + 重建新 SimMode）的延迟定时器
    FTimerHandle RecreateTimerHandle_;
    // BEIMING patch: 首次启动时记录的各载具 Pawn 初始位姿（键为弱引用，Pawn 销毁后条目自动失效）
    TMap<TWeakObjectPtr<APawn>, FTransform> InitialVehiclePoses;
};
