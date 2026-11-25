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

UCLASS()
class AIRSIM_API ASimHUD : public AHUD
{
    GENERATED_BODY()

public:
    typedef msr::airlib::ImageCaptureBase::ImageType ImageType;
    typedef msr::airlib::AirSimSettings AirSimSettings;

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
    // BEIMING patch: 机型级配置文件。默认 "settings.json"；机型切换时由 DroneModelSwitcher
    // 覆盖为 "settings_<机型>.json"（放在同一目录），getSettingsText / getSettingsFilePath
    // 均以它为文件名按原查找顺序定位（命令行 -settings= 仍最高优先）
    FString ActiveSettingsFileName = TEXT("settings.json");
    const FString& GetActiveSettingsFileName() const { return ActiveSettingsFileName; }
    /** BEIMING patch: 切换生效的 settings 文件并原地重建 SimMode（重读文件、重启 API server） */
    void SetSettingsFileAndRecreate(const FString& FileName);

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
};
