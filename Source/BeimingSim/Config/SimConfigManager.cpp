#include "Config/SimConfigManager.h"
#include "Config/UI/SimEnvironmentWidget.h"
#include "Config/UI/SimSettingsWidget.h"
#include "UI/Common/SimRebuildOverlay.h"
#include "Switch/ControlTargetSwitcher.h"
#include "Drone/Services/DroneAirframeHotSwap.h"
#include "Engine/World.h"
#include "EngineUtils.h"

// SimHUD：绑定 SimMode 重建完成事件，重建结束后自动淡出转圈提示框
#include "SimHUD/SimHUD.h"
// GetActiveVehicleName：SimMode（API provider）与 PawnSimApi（载具名）
#include "SimMode/SimModeBase.h"
#include "PawnSimApi.h"
#include "Components/InputComponent.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"

ASimConfigManager::ASimConfigManager()
{
    PrimaryActorTick.bCanEverTick = false;
}

void ASimConfigManager::BeginPlay()
{
    Super::BeginPlay();

    // 服务在 BeginPlay 创建：此时 GetWorld() 已有效；各服务只依赖同一个 World/settings 文件。
    UWorld* World = GetWorld();
    EnvironmentController = MakeUnique<FSimEnvironmentController>(World);
    SettingsRepository = MakeUnique<FSimSettingsRepository>(World);
    EntryProvider = MakeUnique<FSimSettingsEntryService>(*SettingsRepository);
    DeviceProvider = MakeUnique<FSimSettingsDeviceService>(*SettingsRepository);

    // GameMode 的 BeginPlay 早于 SimHUD → SimMode 的 BeginPlay（SIMMODE 静态指针在构造函数
    // 里就已赋值，但 physics_world_ 要到 SimModeWorldBase::BeginPlay 才创建）。
    // 面板构建时会回读 SimMode 状态（暂停/天气/时钟），必须延迟到 BeginPlay 链完成后创建，
    // 否则 isPaused() 解引用空 physics_world_ 直接崩溃。
    GetWorldTimerManager().SetTimer(CreateWidgetTimer, this,
        &ASimConfigManager::CreateWidgetInternal, 0.5f, false);

    BindOpenKey();

    if (GEngine)
    {
        GEngine->AddOnScreenDebugMessage((uint64)GetUniqueID(), 10.f, FColor::Cyan,
            TEXT("按 O 打开仿真配置面板"));
    }
}

void ASimConfigManager::CreateWidgetInternal()
{
    if (!PanelWidget)
    {
        PanelWidget = CreateWidget<USimEnvironmentWidget>(GetWorld(), USimEnvironmentWidget::StaticClass());
    }
    if (!PanelWidget)
    {
        UE_LOG(LogTemp, Warning, TEXT("SimConfig: 环境配置面板创建失败"));
    }
    else
    {
        PanelWidget->BuildPanel(this);
        PanelWidget->AddToViewport(101);
    }

    if (!SettingsWidget)
    {
        SettingsWidget = CreateWidget<USimSettingsWidget>(GetWorld(), USimSettingsWidget::StaticClass());
    }
    if (!SettingsWidget)
    {
        UE_LOG(LogTemp, Warning, TEXT("SimConfig: settings 配置面板创建失败"));
        return;
    }
    SettingsWidget->BuildPanel(this);
    SettingsWidget->AddToViewport(102);

    // "正在重建仿真"提示框：置顶显示（zorder 高于机型菜单与各配置面板），
    // 并绑定 SimHUD 重建完成事件——重建真正结束（成功或失败）后自动淡出
    if (!RebuildOverlay)
    {
        RebuildOverlay = CreateWidget<USimRebuildOverlay>(GetWorld(), USimRebuildOverlay::StaticClass());
    }
    if (RebuildOverlay)
    {
        RebuildOverlay->BuildOverlay();
        RebuildOverlay->AddToViewport(103);
        RebuildOverlay->Hide();
        for (TActorIterator<ASimHUD> It(GetWorld()); It; ++It)
        {
            It->OnSimModeRecreated.AddWeakLambda(this, [this](bool /*bSuccess*/)
            {
                if (RebuildOverlay)
                {
                    RebuildOverlay->Hide();
                }
            });
            break;
        }
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("SimConfig: 重建提示框创建失败"));
    }
}

void ASimConfigManager::BeginRebuildNotify()
{
    // 重建开始：先亮出转圈提示框（zorder 最顶），随后调用方再丝滑收起菜单/面板，
    // 收起过程与提示框淡入同时进行，重建完成后提示框自动淡出
    if (RebuildOverlay)
    {
        RebuildOverlay->Show();
    }
}

void ASimConfigManager::BindOpenKey()
{
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    if (PC && PC->InputComponent)
    {
        PC->InputComponent->BindKey(EKeys::O, IE_Pressed, this, &ASimConfigManager::TogglePanelFromKey);
        // ESC：收起当前打开的配置面板（与 ControlTargetSwitcher 的菜单收起绑定并存，各关各的）
        PC->InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &ASimConfigManager::OnEscapePressed);
    }
    else
    {
        // PlayerController 尚未就绪时稍后重试（与 ControlTargetSwitcher 的 Tab 绑定同一模式）
        GetWorldTimerManager().SetTimer(BindRetryTimer, this,
            &ASimConfigManager::BindOpenKey, 1.0f, false);
    }
}

void ASimConfigManager::OnEscapePressed()
{
    // 打开了啥就关啥：settings.json 面板与环境面板互不依赖，各自独立收起
    if (SettingsWidget && SettingsWidget->IsOpen())
    {
        SettingsWidget->ClosePanel();
    }
    if (PanelWidget && PanelWidget->IsOpen())
    {
        PanelWidget->TogglePanel();
    }
}

void ASimConfigManager::TogglePanelFromKey()
{
    TogglePanel();
}

void ASimConfigManager::TogglePanel()
{
    // O 键：切换环境配置面板（天气/风/时间/暂停）
    if (PanelWidget)
    {
        PanelWidget->TogglePanel();
    }
}

bool ASimConfigManager::IsAnyPanelOpen() const
{
    return (SettingsWidget && SettingsWidget->IsOpen())
        || (PanelWidget && PanelWidget->IsOpen());
}

void ASimConfigManager::OpenSettingsPanel(const FString& PreferEntryName)
{
    // 记录面板关联机型：写回重建成功后联动把外观切到该机型
    //（"在调什么机型、保存重建后就是什么机型"）
    PendingSettingsModelName = PreferEntryName;

    // 机型条目"设置"按钮：强制展开居中的 settings.json 面板并选中对应载具条目
    if (SettingsWidget)
    {
        SettingsWidget->OpenPanel(PreferEntryName);
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("SimConfig: settings 配置面板尚未就绪"));
    }
}

void ASimConfigManager::ApplyPendingModelAppearance()
{
    if (PendingSettingsModelName.IsEmpty())
    {
        return;
    }
    for (TActorIterator<AControlTargetSwitcher> It(GetWorld()); It; ++It)
    {
        It->ApplyModelAppearance(PendingSettingsModelName);
        return;
    }
}

void ASimConfigManager::CloseSettingsPanel()
{
    // 机型菜单收起时联动收起：settings 面板仅在菜单打开期间存在
    if (SettingsWidget)
    {
        SettingsWidget->ClosePanel();
    }
}

void ASimConfigManager::CloseSwitcherMenu()
{
    // 配置保存后的联动收口（见头文件说明）；SimConfigManager 已依赖 Switch 模块
    // 做外观联动（ApplyPendingModelAppearance），菜单收起同样收在协调层
    for (TActorIterator<AControlTargetSwitcher> It(GetWorld()); It; ++It)
    {
        It->CloseMenu();
        return;
    }
}

void ASimConfigManager::ApplyLive(bool bWeatherEnabled, float Rain, float Snow, float Dust, float Fog,
    const FVector& WindNed, bool bPaused)
{
    if (EnvironmentController.IsValid())
    {
        EnvironmentController->ApplyLive(bWeatherEnabled, Rain, Snow, Dust, Fog, WindNed, bPaused);
    }
}

void ASimConfigManager::ApplyTimeOfDay(int32 PresetIndex)
{
    if (EnvironmentController.IsValid())
    {
        EnvironmentController->ApplyTimeOfDay(PresetIndex);
    }
}

FString ASimConfigManager::GetSettingsFilePath() const
{
    return SettingsRepository.IsValid() ? SettingsRepository->GetSettingsFilePath() : FString();
}

FString ASimConfigManager::GetActiveVehicleName()
{
    // 当前控制的机型 = SimMode API provider 里第一个多旋翼 PawnSimApi 的载具名
    //（与 DroneAirframeHotSwap 的热换装目标是同一个）
    for (TActorIterator<ASimModeBase> It(GetWorld()); It; ++It)
    {
        auto* Provider = It->getApiProvider();
        if (!Provider)
        {
            return FString();
        }
        for (msr::airlib::VehicleSimApiBase* SimApi : Provider->getVehicleSimApis())
        {
            auto* PawnApi = static_cast<PawnSimApi*>(SimApi);
            if (PawnApi)
            {
                return UTF8_TO_TCHAR(PawnApi->getVehicleName().c_str());
            }
        }
        return FString();
    }
    return FString();
}

void ASimConfigManager::GetEntryList(TArray<FSimSettingsEntry>& OutEntries) const
{
    if (EntryProvider.IsValid())
    {
        EntryProvider->GetEntryList(OutEntries);
    }
    else
    {
        OutEntries.Reset();
    }
}

void ASimConfigManager::GetEntryParams(const FSimSettingsEntry& Entry, TArray<FSimSettingParam>& OutParams) const
{
    if (EntryProvider.IsValid())
    {
        EntryProvider->GetEntryParams(Entry, OutParams);
    }
    else
    {
        OutParams.Reset();
    }
}

bool ASimConfigManager::ApplyEntryParams(const FSimSettingsEntry& Entry, const TArray<FSimSettingParam>& Params)
{
    // 写回成功后，联动把外观切到面板关联机型（EntryProvider 只负责落盘，生效由 ApplySavedSettingsHot 统一热换装）
    const bool bOk = EntryProvider.IsValid() &&
        EntryProvider->ApplyEntryParams(Entry, Params);
    if (bOk)
    {
        ApplyPendingModelAppearance();
    }
    return bOk;
}

bool ASimConfigManager::ApplySavedSettingsHot()
{
    // 保存后的统一生效路线：重新解析当前生效 settings 文件并原地热换装
    //（设备热插拔/参数更新/相机灯光刷新，PX4 断开重连+位姿回起飞点，无卡顿）。
    // 全局段（ViewMode/ClockType/OriginGeopoint 等）不在热换装覆盖范围内，
    // 热生效失败时回退重建 SimMode（转圈提示 → RecreateSimMode）
    if (FDroneAirframeHotSwap::HotApplyActiveSettingsFile(GetWorld()))
    {
        ApplyPendingModelAppearance();
        return true;
    }
    UE_LOG(LogTemp, Warning, TEXT("SimConfig: settings 热生效失败，回退重建 SimMode"));
    BeginRebuildNotify();
    return SettingsRepository.IsValid() && SettingsRepository->RecreateSimMode();
}

bool ASimConfigManager::AddVehicleSensor(const FString& VehicleName, const FString& SensorName,
    int32 SensorType, const TArray<FSimSettingParam>& Params, bool bHotApply)
{
    // DeviceProvider 只负责落盘（不再内部重建）；bHotApply 时走热生效路线
    //（批量写入场景传 false，由调用方统一做一次热生效，避免背靠背 PX4 重连卡死）
    const bool bOk = DeviceProvider.IsValid() && DeviceProvider->AddVehicleSensor(VehicleName, SensorName, SensorType, Params);
    if (bOk && bHotApply)
    {
        ApplyPendingModelAppearance();
        ApplySavedSettingsHot();
    }
    return bOk;
}

bool ASimConfigManager::AddVehicleCamera(const FString& VehicleName, const FString& CameraName,
    int32 ImageType, const TArray<FSimSettingParam>& Params, bool bHotApply)
{
    const bool bOk = DeviceProvider.IsValid() && DeviceProvider->AddVehicleCamera(VehicleName, CameraName, ImageType, Params);
    if (bOk && bHotApply)
    {
        ApplyPendingModelAppearance();
        ApplySavedSettingsHot();
    }
    return bOk;
}

bool ASimConfigManager::CanRemoveVehicleDevice(const FSimSettingsEntry& Entry) const
{
    return DeviceProvider.IsValid() && DeviceProvider->CanRemoveVehicleDevice(Entry);
}

bool ASimConfigManager::HasVehicleDevice(const FString& VehicleName, const FString& DeviceName) const
{
    return DeviceProvider.IsValid() && DeviceProvider->HasVehicleDevice(VehicleName, DeviceName);
}

bool ASimConfigManager::RemoveVehicleDevice(const FSimSettingsEntry& Entry)
{
    const bool bOk = DeviceProvider.IsValid() && DeviceProvider->RemoveVehicleDevice(Entry);
    if (bOk)
    {
        ApplySavedSettingsHot();
    }
    return bOk;
}
