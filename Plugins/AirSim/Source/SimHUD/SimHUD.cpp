#include "SimHUD.h"
#include "UObject/ConstructorHelpers.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/FileHelper.h"
#include "TimerManager.h"
#include "EngineUtils.h"

#include "Vehicles/Multirotor/SimModeWorldMultiRotor.h"
#include "Vehicles/Car/SimModeCar.h"
#include "Vehicles/SkidSteer/SimModeSkidVehicle.h"
#include "Vehicles/ComputerVision/SimModeComputerVision.h"
// BEIMING patch: 多旋翼 Pawn 类型（初始起飞位姿记录/恢复按该类型遍历载具）
#include "Vehicles/Multirotor/FlyingPawn.h"

#include "common/AirSimSettings.hpp"
#include <stdexcept>

ASimHUD::ASimHUD()
{
    static ConstructorHelpers::FClassFinder<UUserWidget> hud_widget_class(TEXT("WidgetBlueprint'/AirSim/Blueprints/BP_SimHUDWidget'"));
    widget_class_ = hud_widget_class.Succeeded() ? hud_widget_class.Class : nullptr;
}

void ASimHUD::BeginPlay()
{
    Super::BeginPlay();

    try {
        UAirBlueprintLib::OnBeginPlay();
        initializeSettings();
        loadLevel();

        // Prevent a MavLink connection being established if changing levels
        if (map_changed_) return;

        setUnrealEngineSettings();
        createSimMode();
        // BEIMING patch: SimMode 同步生成载具 Pawn，此处立即记录初始起飞位姿；
        // 个别时序下 Pawn 若还未生成，由 Tick 兜底重试
        CaptureInitialVehiclePoses();
        createMainWidget();
        setupInputBindings();
        if (simmode_)
            simmode_->startApiServer();
    }
    catch (std::exception& ex) {
        UAirBlueprintLib::LogMessageString("Error at startup: ", ex.what(), LogDebugLevel::Failure);
        //FGenericPlatformMisc::PlatformInit();
        //FGenericPlatformMisc::MessageBoxExt(EAppMsgType::Ok, TEXT("Error at Startup"), ANSI_TO_TCHAR(ex.what()));
        UAirBlueprintLib::ShowMessage(EAppMsgType::Ok, std::string("Error at startup: ") + ex.what(), "Error");
    }
}

void ASimHUD::Tick(float DeltaSeconds)
{
    // BEIMING patch: BeginPlay 时 Pawn 若尚未生成，此处兜底补记初始位姿（已记录则立即返回）
    CaptureInitialVehiclePoses();

    if (simmode_ && simmode_->EnableReport)
        widget_->updateDebugReport(simmode_->getDebugReport());
}

void ASimHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (simmode_)
        simmode_->stopApiServer();

    if (widget_) {
        widget_->Destruct();
        widget_ = nullptr;
    }
    if (simmode_) {
        simmode_->Destroy();
        simmode_ = nullptr;
    }

    // BEIMING patch: 关卡卸载/PIE 结束时清空初始位姿记录（新关卡需重新记录）
    InitialVehiclePoses.Empty();

    UAirBlueprintLib::OnEndPlay();

    Super::EndPlay(EndPlayReason);
}

// BEIMING patch: 记录当前所有载具 Pawn 的位姿为"初始起飞位姿"（只在首次见到时记录）。
// 机型切换/配置面板重建 SimMode 时旧 Pawn 会被新 SimMode 复用，若不先送回初始
// 位置，Pawn 的当前位置就会成为新 SimMode 的 NED 原点与起飞点
void ASimHUD::CaptureInitialVehiclePoses()
{
    for (TActorIterator<AFlyingPawn> It(GetWorld()); It; ++It)
    {
        TWeakObjectPtr<APawn> PawnPtr(*It);
        if (!InitialVehiclePoses.Contains(PawnPtr))
        {
            InitialVehiclePoses.Add(PawnPtr, It->GetActorTransform());
            UAirBlueprintLib::LogMessageString(
                "BEIMING patch: recorded initial vehicle pose: ",
                TCHAR_TO_UTF8(*It->GetName()), LogDebugLevel::Informational);
        }
    }
}

// BEIMING patch: 把所有记录过的载具 Pawn 传送回初始起飞位姿（TeleportPhysics）。
// 只能在旧 SimMode 已销毁（物理/线程已停）且新 SimMode 尚未创建的窗口期调用，
// 新 SimMode 随后会以此位姿为 NED 原点、初始起飞点与物理初始状态
void ASimHUD::RestoreVehiclesToInitialPoses()
{
    for (const auto& Entry : InitialVehiclePoses)
    {
        APawn* Pawn = Entry.Key.Get();
        if (IsValid(Pawn))
        {
            Pawn->SetActorLocationAndRotation(Entry.Value.GetLocation(), Entry.Value.GetRotation(),
                false, nullptr, ETeleportType::TeleportPhysics);
        }
    }
}

void ASimHUD::toggleRecordHandler()
{
    simmode_->toggleRecording();
}

void ASimHUD::inputEventToggleRecording()
{
    toggleRecordHandler();
}

void ASimHUD::inputEventToggleReport()
{
    simmode_->EnableReport = !simmode_->EnableReport;
    widget_->setReportVisible(simmode_->EnableReport);
}

void ASimHUD::inputEventToggleHelp()
{
    widget_->toggleHelpVisibility();
}

void ASimHUD::inputEventToggleTrace()
{
    simmode_->toggleTraceAll();
}

void ASimHUD::updateWidgetSubwindowVisibility()
{
    for (int window_index = 0; window_index < AirSimSettings::kSubwindowCount; ++window_index) {
        APIPCamera* camera = subwindow_cameras_[window_index];
        ImageType camera_type = getSubWindowSettings().at(window_index).image_type;
		std::string annotation_name = getSubWindowSettings().at(window_index).annotation_name;

        if (camera_type == ImageType::Annotation) {
            if (simmode_->DoesAnnotationLayerExist(FString(annotation_name.c_str()))) {
                bool is_visible = getSubWindowSettings().at(window_index).visible && camera != nullptr;

                if (camera != nullptr) {
                    camera->setCameraTypeEnabled(camera_type, is_visible, annotation_name);
                    //sub-window captures don't count as a request, set bCaptureEveryFrame and bCaptureOnMovement to display so we can show correctly the subwindow
                    camera->setCameraTypeUpdate(camera_type, false, annotation_name);
                }

                widget_->setSubwindowVisibility(window_index,
                    is_visible,
                    is_visible ? camera->getRenderTarget(camera_type, false, annotation_name) : nullptr);
            }
        }
        else {
            bool is_visible = getSubWindowSettings().at(window_index).visible && camera != nullptr;

            if (camera != nullptr) {
                camera->setCameraTypeEnabled(camera_type, is_visible, annotation_name);
                //sub-window captures don't count as a request, set bCaptureEveryFrame and bCaptureOnMovement to display so we can show correctly the subwindow
                camera->setCameraTypeUpdate(camera_type, false, annotation_name);
            }

            widget_->setSubwindowVisibility(window_index,
                is_visible,
                is_visible ? camera->getRenderTarget(camera_type, false, annotation_name) : nullptr);
        }
    }
}

bool ASimHUD::isWidgetSubwindowVisible(int window_index)
{
    return widget_->getSubwindowVisibility(window_index) != 0;
}

void ASimHUD::toggleSubwindowVisibility(int window_index)
{
    getSubWindowSettings().at(window_index).visible = !getSubWindowSettings().at(window_index).visible;
    updateWidgetSubwindowVisibility();
}

void ASimHUD::inputEventToggleSubwindow0()
{
    toggleSubwindowVisibility(0);
}

void ASimHUD::inputEventToggleSubwindow1()
{
    toggleSubwindowVisibility(1);
}

void ASimHUD::inputEventToggleSubwindow2()
{
    toggleSubwindowVisibility(2);
}

void ASimHUD::inputEventToggleAll()
{
    getSubWindowSettings().at(0).visible = !getSubWindowSettings().at(0).visible;
    getSubWindowSettings().at(1).visible = getSubWindowSettings().at(2).visible = getSubWindowSettings().at(0).visible;
    updateWidgetSubwindowVisibility();
}

void ASimHUD::createMainWidget()
{
    //create main widget
    if (widget_class_ != nullptr) {
        APlayerController* player_controller = this->GetWorld()->GetFirstPlayerController();
        TObjectPtr<APawn> pawn = player_controller->GetPawn();
        if (pawn) {
            std::string pawn_name = std::string(TCHAR_TO_ANSI(*pawn->GetName()));
            Utils::log(pawn_name);
        }
        else {
            UAirBlueprintLib::ShowMessage(EAppMsgType::Ok, std::string("There were no compatible vehicles created for current SimMode! Check your settings.json."), "Error");
            UAirBlueprintLib::LogMessage(TEXT("There were no compatible vehicles created for current SimMode! Check your settings.json."), TEXT(""), LogDebugLevel::Failure);
        }

        widget_ = CreateWidget<USimHUDWidget>(player_controller, widget_class_);
    }
    else {
        widget_ = nullptr;
        UAirBlueprintLib::LogMessage(TEXT("Cannot instantiate BP_SimHUDWidget blueprint!"), TEXT(""), LogDebugLevel::Failure);
    }

    initializeSubWindows();

    widget_->AddToViewport();

    //synchronize PIP views
    widget_->initializeForPlay();
    if (simmode_)
        widget_->setReportVisible(simmode_->EnableReport);
    widget_->setOnToggleRecordingHandler(std::bind(&ASimHUD::toggleRecordHandler, this));
    widget_->setRecordButtonVisibility(AirSimSettings::singleton().is_record_ui_visible);
    updateWidgetSubwindowVisibility();
}

void ASimHUD::setUnrealEngineSettings()
{
    //TODO: should we only do below on SceneCapture2D components and cameras?
    //avoid motion blur so capture images don't get
    //GetWorld()->GetGameViewport()->GetEngineShowFlags()->SetMotionBlur(false);

    //use two different methods to set console var because sometime it doesn't seem to work
    //BEIMING patch: 以 SetByConsole 优先级设置, 避免机型切换重建 SimMode 时,
    //ExecuteConsoleCommand(同值, 高优先级)已登记后此处 SetByCode 再设被拒并刷警告
    static const auto custom_depth_var = IConsoleManager::Get().FindConsoleVariable(TEXT("r.CustomDepth"));
    custom_depth_var->Set(3, ECVF_SetByConsole);

    //Equivalent to enabling Custom Stencil in Project > Settings > Rendering > Postprocessing
    UKismetSystemLibrary::ExecuteConsoleCommand(GetWorld(), FString("r.CustomDepth 3"));

    //during startup we init stencil IDs to random hash and it takes long time for large environments
    //we get error that GameThread has timed out after 30 sec waiting on render thread
    static const auto render_timeout_var = IConsoleManager::Get().FindConsoleVariable(TEXT("g.TimeoutForBlockOnRenderFence"));
    render_timeout_var->Set(300000);
}

void ASimHUD::setupInputBindings()
{
    UAirBlueprintLib::EnableInput(this);

    UAirBlueprintLib::BindActionToKey("inputEventToggleRecording", EKeys::R, this, &ASimHUD::inputEventToggleRecording);
    UAirBlueprintLib::BindActionToKey("InputEventToggleReport", EKeys::Semicolon, this, &ASimHUD::inputEventToggleReport);
    UAirBlueprintLib::BindActionToKey("InputEventToggleHelp", EKeys::F1, this, &ASimHUD::inputEventToggleHelp);
    UAirBlueprintLib::BindActionToKey("InputEventToggleTrace", EKeys::T, this, &ASimHUD::inputEventToggleTrace);

    UAirBlueprintLib::BindActionToKey("InputEventToggleSubwindow0", EKeys::One, this, &ASimHUD::inputEventToggleSubwindow0);
    UAirBlueprintLib::BindActionToKey("InputEventToggleSubwindow1", EKeys::Two, this, &ASimHUD::inputEventToggleSubwindow1);
    UAirBlueprintLib::BindActionToKey("InputEventToggleSubwindow2", EKeys::Three, this, &ASimHUD::inputEventToggleSubwindow2);
    UAirBlueprintLib::BindActionToKey("InputEventToggleAll", EKeys::Zero, this, &ASimHUD::inputEventToggleAll);
}

void ASimHUD::initializeSettings()
{
    std::string settingsText;
    if (getSettingsText(settingsText))
        AirSimSettings::initializeSettings(settingsText);
    else
        AirSimSettings::createDefaultSettingsFile();

    AirSimSettings::singleton().load(std::bind(&ASimHUD::getSimModeFromUser, this));
    for (const auto& warning : AirSimSettings::singleton().warning_messages) {
        UAirBlueprintLib::LogMessageString(warning, "", LogDebugLevel::Failure);
    }
    for (const auto& error : AirSimSettings::singleton().error_messages) {
        UAirBlueprintLib::ShowMessage(EAppMsgType::Ok, error, "settings.json");
    }
}

FString ASimHUD::getSettingsFilePath() const
{
    // 命令行 -settings= 仅支持路径形式；若为内联 JSON（路径不存在）则回退到后续查找
    const TCHAR* commandLineArgs = FCommandLine::Get();
    FString settingsPathFString;
    if (FParse::Value(commandLineArgs, TEXT("-settings="), settingsPathFString, false) &&
        FPaths::FileExists(settingsPathFString)) {
        return FPaths::ConvertRelativePathToFull(settingsPathFString);
    }

    // BEIMING patch: 按"当前生效文件名"查找（默认 settings.json，机型切换时为 settings_<机型>.json）
    const FString FileName = ActiveSettingsFileName;

    FString path = FString(msr::airlib::Settings::getExecutableFullPath(TCHAR_TO_UTF8(*FileName)).c_str());
    if (FPaths::FileExists(path))
        return FPaths::ConvertRelativePathToFull(path);

    path = getLaunchPath(TCHAR_TO_UTF8(*FileName));
    if (FPaths::FileExists(path))
        return path;

    // 未找到任何 settings 文件时返回文档目录路径（与 createDefaultSettingsFile 的落盘位置一致）
    return FPaths::ConvertRelativePathToFull(
        FString(msr::airlib::Settings::getUserDirectoryFullPath(TCHAR_TO_UTF8(*FileName)).c_str()));
}

void ASimHUD::RecreateSimMode()
{
    // BEIMING patch: 防重入——0.5s 延迟窗口内再次触发重建时，仅更新
    // ActiveSettingsFileName（调用方已先行覆盖），由已排队的重建读取生效
    if (GetWorldTimerManager().IsTimerActive(RecreateTimerHandle_)) {
        return;
    }

    if (simmode_) {
        // BEIMING patch: stopApiServer 已把 RPC server 的关停+销毁移交辅助线程
        // （客户端在线时同步关停存在竞态崩溃/死锁，见 RpcLibServerBase.cpp）。
        // 旧 SimMode（api_provider_/各载具 API 是在途 RPC handler 的调用目标）
        // 延迟销毁，给辅助线程留出 quiesce worker 的时间窗口，避免在途调用悬空
        simmode_->stopApiServer();
        ASimModeBase* old_simmode = simmode_;
        simmode_ = nullptr;

        GetWorldTimerManager().SetTimer(
            RecreateTimerHandle_,
            FTimerDelegate::CreateWeakLambda(this, [this, old_simmode]() {
                if (IsValid(old_simmode)) {
                    old_simmode->Destroy();
                }
                // BEIMING patch: 旧 SimMode 已销毁（物理已停）、新 SimMode 尚未创建，
                // 在此窗口期把载具送回初始起飞位姿，避免新 SimMode 以"当前位置"
                // 为 NED 原点/起飞点，导致机型切换后无人机原地重生
                RestoreVehiclesToInitialPoses();
                recreateSimModeInternal();
            }),
            0.5f, false);
    }
    else {
        recreateSimModeInternal();
    }
}

void ASimHUD::SetSettingsFileAndRecreate(const FString& FileName)
{
    // BEIMING patch: 覆盖"当前生效文件名"后重建 SimMode。
    // 空串回退默认 settings.json；重建延迟一帧执行（见 RecreateSimMode），
    // 因此 ActiveSettingsFileName 必须是成员（recreateSimModeInternal 下一帧才读取）。
    ActiveSettingsFileName = FileName.IsEmpty() ? TEXT("settings.json") : FileName;
    RecreateSimMode();
}

void ASimHUD::SetActiveSettingsFileName(const FString& FileName)
{
    // BEIMING patch: 只改"生效文件名"，不重建 SimMode（重建语义见 SetSettingsFileAndRecreate）。
    // 配置面板打开前调用：面板回读/写回/保存重建都按 getSettingsText /
    // getSettingsFilePath 的查找顺序落到这里指向的文件
    const FString OldName = ActiveSettingsFileName;
    ActiveSettingsFileName = FileName.IsEmpty() ? TEXT("settings.json") : FileName;
}

void ASimHUD::recreateSimModeInternal()
{
    try {
        initializeSettings();
        setUnrealEngineSettings();
        createSimMode();
        if (simmode_) {
            simmode_->startApiServer();
            initializeSubWindows();
            if (widget_)
                updateWidgetSubwindowVisibility();
        }
        UAirBlueprintLib::LogMessageString("SimMode re-created with new settings", "", LogDebugLevel::Informational);

        // BEIMING patch: 每轮重建留下一大批垃圾 UObject（旧 SimMode 整棵对象树、
        // 旧相机/组件/MID/RT 等）。PIE 下 GC 周期长，这些垃圾迟迟不回收，连续
        // 切换机型时内存单调增长、GC 越来越慢，表现为"越换越卡"。重建完成后
        // 立即强制全量 GC，把垃圾清干净，切断累积趋势（代价是切换瞬间一次
        // 约 100~300ms 的卡顿，属于切换固有开销）
        CollectGarbage(RF_NoFlags);

        // BEIMING patch: 重建真正完成，通知游戏侧 UI 收尾（如隐藏"正在重建"提示框）
        OnSimModeRecreated.Broadcast(true);
    }
    catch (std::exception& ex) {
        UAirBlueprintLib::LogMessageString("Error re-creating SimMode: ", ex.what(), LogDebugLevel::Failure);
        // BEIMING patch: 重建失败同样通知（提示框不能卡在屏幕上）
        OnSimModeRecreated.Broadcast(false);
        UAirBlueprintLib::ShowMessage(EAppMsgType::Ok, std::string("Error re-creating SimMode: ") + ex.what(), "Error");
    }
}

const std::vector<ASimHUD::AirSimSettings::SubwindowSetting>& ASimHUD::getSubWindowSettings() const
{
    return AirSimSettings::singleton().subwindow_settings;
}

std::vector<ASimHUD::AirSimSettings::SubwindowSetting>& ASimHUD::getSubWindowSettings()
{
    return AirSimSettings::singleton().subwindow_settings;
}

std::string ASimHUD::getSimModeFromUser()
{
    if (EAppReturnType::No == UAirBlueprintLib::ShowMessage(EAppMsgType::YesNo,
                                                            "Would you like to use car/skid-vehicle simulation? Choose no to use quadrotor simulation.",
                                                            "Choose Vehicle")) {
        return AirSimSettings::kSimModeTypeMultirotor;
    }
    else
        if (EAppReturnType::No == UAirBlueprintLib::ShowMessage(EAppMsgType::YesNo,
                                                                "Would you like to use car simulation? Choose no to use skid-vehicle simulation.",
                                                                "Choose Vehicle")) {
            return AirSimSettings::kSimModeTypeSkidVehicle;
        }
        else
            return AirSimSettings::kSimModeTypeCar;
}

void ASimHUD::loadLevel()
{
    UAirBlueprintLib::RunCommandOnGameThread([&]() { this->map_changed_ = UAirBlueprintLib::loadLevel(this->GetWorld(), FString(AirSimSettings::singleton().level_name.c_str())); }, true);
}

void ASimHUD::createSimMode()
{
    std::string simmode_name = AirSimSettings::singleton().simmode_name;

    FActorSpawnParameters simmode_spawn_params;
    simmode_spawn_params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

    //spawn at origin. We will use this to do global NED transforms, for ex, non-vehicle objects in environment
    if (simmode_name == AirSimSettings::kSimModeTypeMultirotor)
        simmode_ = this->GetWorld()->SpawnActor<ASimModeWorldMultiRotor>(FVector::ZeroVector,
                                                                         FRotator::ZeroRotator,
                                                                         simmode_spawn_params);
    else if (simmode_name == AirSimSettings::kSimModeTypeCar)
        simmode_ = this->GetWorld()->SpawnActor<ASimModeCar>(FVector::ZeroVector,
                                                             FRotator::ZeroRotator,
                                                             simmode_spawn_params);
    else if (simmode_name == AirSimSettings::kSimModeTypeSkidVehicle)
        simmode_ = this->GetWorld()->SpawnActor<ASimModeSkidVehicle>(FVector::ZeroVector,
                                                                     FRotator::ZeroRotator,
                                                                     simmode_spawn_params);
    else if (simmode_name == AirSimSettings::kSimModeTypeComputerVision)
        simmode_ = this->GetWorld()->SpawnActor<ASimModeComputerVision>(FVector::ZeroVector,
                                                                        FRotator::ZeroRotator,
                                                                        simmode_spawn_params);
    else {
        UAirBlueprintLib::ShowMessage(EAppMsgType::Ok, std::string("SimMode is not valid: ") + simmode_name, "Error");
        UAirBlueprintLib::LogMessageString("SimMode is not valid: ", simmode_name, LogDebugLevel::Failure);
    }
}

void ASimHUD::initializeSubWindows()
{
    if (!simmode_)
        return;

    auto default_vehicle_sim_api = simmode_->getVehicleSimApi();

    if (default_vehicle_sim_api) {
        auto camera_count = default_vehicle_sim_api->getCameraCount();

        //setup defaults
        if (camera_count > 0) {
            subwindow_cameras_[0] = default_vehicle_sim_api->getCamera("");
            subwindow_cameras_[1] = default_vehicle_sim_api->getCamera(""); //camera_count > 3 ? 3 : 0
            subwindow_cameras_[2] = default_vehicle_sim_api->getCamera(""); //camera_count > 4 ? 4 : 0
        }
        else
            subwindow_cameras_[0] = subwindow_cameras_[1] = subwindow_cameras_[2] = nullptr;
    }

    for (const auto& setting : getSubWindowSettings()) {
        APIPCamera* camera = simmode_->getCamera(msr::airlib::CameraDetails(setting.camera_name, setting.vehicle_name));
        if (camera)
            subwindow_cameras_[setting.window_index] = camera;
        else
            UAirBlueprintLib::LogMessageString("Invalid Camera settings in <SubWindows> element",
                                               std::to_string(setting.window_index),
                                               LogDebugLevel::Failure);
    }
}

FString ASimHUD::getLaunchPath(const std::string& filename)
{
    FString launch_rel_path = FPaths::LaunchDir();
    FString abs_path = FPaths::ConvertRelativePathToFull(launch_rel_path);
    return FPaths::Combine(abs_path, FString(filename.c_str()));
}

// Attempts to parse the settings text from one of multiple locations.
// First, check the command line for settings provided via "-s" or "--settings" arguments
// Next, check the executable's working directory for the settings file.
// Finally, check the user's documents folder.
// If the settings file cannot be read, throw an exception

bool ASimHUD::getSettingsText(std::string& settingsText)
{
    // BEIMING patch: 按"当前生效文件名"查找（默认 settings.json，机型切换时为 settings_<机型>.json）
    const std::string FileName = TCHAR_TO_UTF8(*ActiveSettingsFileName);
    return (getSettingsTextFromCommandLine(settingsText) ||
            readSettingsTextFromFile(FString(msr::airlib::Settings::getExecutableFullPath(FileName).c_str()), settingsText) ||
            readSettingsTextFromFile(getLaunchPath(FileName), settingsText) ||
            readSettingsTextFromFile(FString(msr::airlib::Settings::Settings::getUserDirectoryFullPath(FileName).c_str()), settingsText));
}

// Attempts to parse the settings file path or the settings text from the command line
// Looks for the flag "-settings=". If it exists, settingsText will be set to the value.
// Example (Path): AirSim.exe -settings="C:\path\to\settings.json"
// Example (Text): AirSim.exe -settings={"foo":"bar"} -> settingsText will be set to {"foo":"bar"}
// Returns true if the argument is present, false otherwise.
bool ASimHUD::getSettingsTextFromCommandLine(std::string& settingsText)
{
    const TCHAR* commandLineArgs = FCommandLine::Get();
    FString settingsJsonFString;

    if (FParse::Value(commandLineArgs, TEXT("-settings="), settingsJsonFString, false)) {
        if (readSettingsTextFromFile(settingsJsonFString, settingsText)) {
            return true;
        }
        else {
            UAirBlueprintLib::LogMessageString("Loaded settings from commandline: ", TCHAR_TO_UTF8(*settingsJsonFString), LogDebugLevel::Informational);
            settingsText = TCHAR_TO_UTF8(*settingsJsonFString);
            return true;
        }
    }

    return false;
}

bool ASimHUD::readSettingsTextFromFile(const FString& settingsFilepath, std::string& settingsText)
{
    bool found = FPaths::FileExists(settingsFilepath);
    if (found) {
        FString settingsTextFStr;
        bool readSuccessful = FFileHelper::LoadFileToString(settingsTextFStr, *settingsFilepath);
        if (readSuccessful) {
            UAirBlueprintLib::LogMessageString("Loaded settings from ", TCHAR_TO_UTF8(*settingsFilepath), LogDebugLevel::Informational);
            settingsText = TCHAR_TO_UTF8(*settingsTextFStr);
        }
        else {
            UAirBlueprintLib::LogMessageString("Cannot read file ", TCHAR_TO_UTF8(*settingsFilepath), LogDebugLevel::Failure);
            throw std::runtime_error("Cannot read settings file.");
        }
    }

    return found;
}
