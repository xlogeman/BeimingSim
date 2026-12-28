#include "Config/SimConfigManager.h"
#include "Config/Services/SimSettingsEditSession.h"
#include "Config/Services/SimSettingsSaveService.h"
#include "Config/UI/SimSettingsWidget.h"
#include "UI/Common/SimRebuildOverlay.h"
#include "Drone/Services/DroneAirframeHotSwap.h"
#include "Engine/World.h"
#include "EngineUtils.h"

// SimHUD：绑定 SimMode 重建完成事件，重建结束后自动淡出转圈提示框
#include "SimHUD/SimHUD.h"
// GetActiveVehicleName：SimMode（API provider）与 PawnSimApi（载具名）
#include "SimMode/SimModeBase.h"
#include "PawnSimApi.h"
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
    SettingsRepository = MakeUnique<FSimSettingsRepository>(World);
    EntryProvider = MakeUnique<FSimSettingsEntryService>(*SettingsRepository);
    DeviceProvider = MakeUnique<FSimSettingsDeviceService>(*SettingsRepository);

    // 等 SimHUD 完成初始化后绑定重建事件。
    GetWorldTimerManager().SetTimer(CreateWidgetTimer, this,
        &ASimConfigManager::CreateWidgetInternal, 0.5f, false);
}

void ASimConfigManager::CreateWidgetInternal()
{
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

bool ASimConfigManager::IsSettingsPanelOpen() const
{
    return SettingsWidget && SettingsWidget->IsOpen();
}

void ASimConfigManager::OpenSettingsPanel(const FString& PreferEntryName, FSimpleDelegate OnHotApplied)
{
    if (SettingsWidget)
    {
        OnSettingsHotApplied = MoveTemp(OnHotApplied);
        SettingsWidget->OpenPanel(PreferEntryName);
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("SimConfig: settings 配置面板尚未就绪"));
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

bool ASimConfigManager::SaveEdits(FSimSettingsEditSession& Session, FString& Error)
{
    Error.Reset();
    if (!SettingsRepository || !Session.HasChanges())
    {
        Error = SettingsRepository ? TEXT("没有需要保存的修改") : TEXT("配置管理器未就绪");
        return false;
    }
    if (!FSimSettingsSaveService::Save(*SettingsRepository, Session, Error))
    {
        return false;
    }
    Session.Reset();
    if (!ApplySavedSettingsHot())
    {
        Error = TEXT("配置已保存，但运行时应用失败，请检查日志");
    }
    return true;
}

bool ASimConfigManager::ApplySavedSettingsHot()
{
    // 保存后的统一生效路线：重新解析当前生效 settings 文件并原地热换装
    //（设备热插拔/参数更新/相机灯光刷新，PX4 断开重连+位姿回起飞点，无卡顿）。
    // 全局段（ViewMode/ClockType/OriginGeopoint 等）不在热换装覆盖范围内，
    // 热生效失败时回退重建 SimMode（转圈提示 → RecreateSimMode）
    if (FDroneAirframeHotSwap::HotApplyActiveSettingsFile(GetWorld()))
    {
        OnSettingsHotApplied.ExecuteIfBound();
        return true;
    }
    UE_LOG(LogTemp, Warning, TEXT("SimConfig: settings 热生效失败，回退重建 SimMode"));
    BeginRebuildNotify();
    return SettingsRepository.IsValid() && SettingsRepository->RecreateSimMode();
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
