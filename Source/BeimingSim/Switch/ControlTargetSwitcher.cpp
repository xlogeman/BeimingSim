#include "ControlTargetSwitcher.h"
#include "Switch/UI/ControlTargetSwitchWidget.h"
#include "Camera/PiP/CameraPiPManager.h"
#include "Character/UI/CharacterInventoryWidget.h"
#include "Switch/Services/SwitchTargetDiscovery.h"
#include "Drone/Services/DroneAppearanceApplier.h"
#include "Switch/Services/PawnThumbnailLifecycle.h"
#include "Switch/Services/PawnThumbnailService.h"
#include "Switch/Services/CharacterSpawnService.h"
// BEIMING hotswap: 机身热换装路线（beiming.HotSwapEnabled=1 时使用）
#include "Drone/Services/DroneAirframeHotSwap.h"
#include "Switch/Services/SettingsFileSwitcher.h"
#include "Character/Services/CharacterAssetPrewarmer.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Components/InputComponent.h"
#include "GameFramework/PlayerController.h"
#include "Blueprint/UserWidget.h"
#include "TimerManager.h"

// AirSim 多旋翼 Pawn（跨类别切换时判定是否切回无人机）
#include "Vehicles/Multirotor/FlyingPawn.h"
// BEIMING patch: 混合载具 —— AirSim PhysXCar 车（车辆类别切换目标）
#include "Vehicles/Car/CarPawn.h"
#include "PIPCamera.h"
// SimMode：场景无车时通过 createVehicleAtRuntime 现场生成 PhysXCar（同步登记
// settings 单例与 ApiProvider，RPC API 随之可用）
#include "SimMode/SimModeBase.h"
// settings 单例：取 DefaultCar 的 PawnBP 路径给车辆条目缩略图临时实例
#include "common/AirSimSettings.hpp"
// 仿真配置管理器：菜单内"仿真设置"按钮唤出其居中配置面板
#include "Config/SimConfigManager.h"
// 自研 PlayerController：跨类别切换时记录/恢复相机视图模式与输入模式
#include "Core/BeimingSimPlayerController.h"
// AirSim SimHUD：配置面板打开前切换"生效 settings 文件"
#include "SimHUD/SimHUD.h"

// BEIMING hotswap: 机型切换路线开关。
// 1 = 机身热换装路线（默认，无卡顿）；0 = 旧重建路线（回退手段，
// 排查热换装问题时用控制台 beiming.HotSwapEnabled 0 临时切回）。
TAutoConsoleVariable<int32> CVarBeimingHotSwapEnabled(
    TEXT("beiming.HotSwapEnabled"),
    1,
    TEXT("机型切换路线：1=机身热换装（默认），0=重建 SimMode（回退）"));

bool AControlTargetSwitcher::IsHotSwapEnabled()
{
    return CVarBeimingHotSwapEnabled.GetValueOnGameThread() != 0;
}

AControlTargetSwitcher::AControlTargetSwitcher()
{
    PrimaryActorTick.bCanEverTick = false;

    // 商城角色：纯 C++ 角色（无蓝图），登记后与默认人物一起常驻菜单
    ExtraCharacterClasses.Add(TEXT("/Script/BeimingSim.SciFiBeastCharacter"));
    ExtraCharacterDisplayNames.Add(TEXT("SciFi Beast"));
}

void AControlTargetSwitcher::BeginPlay()
{
    Super::BeginPlay();

    FSwitchTargetDiscovery::DiscoverModels(ScanPath, DefaultPawnBlueprintPath, DefaultModelName,
        DiscoveredClasses, DisplayNames);
    FSwitchTargetDiscovery::DiscoverCharacters(CharacterScanPath, CharacterClassPath, CharacterDisplayName,
        ExtraCharacterClasses, ExtraCharacterDisplayNames, CharacterClasses, CharacterNames);
    SpawnedCharacters.SetNum(CharacterClasses.Num());
    FCharacterAssetPrewarmer::Prewarm(CharacterClasses, PrewarmedClasses, PrewarmedMeshes,
        PrewarmedAnimClasses, PrewarmedAnims, PrewarmedBlendSpaces);
    CreateWidgetInternal();
    BindTabKey();
    SyncInitialSelection();

    if (GEngine)
    {
        GEngine->AddOnScreenDebugMessage((uint64)GetUniqueID(), 10.f, FColor::Cyan,
            TEXT("按 Tab 打开操控对象选择菜单"));
    }

    // 延迟一帧多，等关卡与渲染状态就绪后再生成预览缩略图
    GetWorldTimerManager().SetTimer(ThumbnailTimer, this,
        &AControlTargetSwitcher::GenerateThumbnails, 0.25f, false);
}

void AControlTargetSwitcher::GenerateThumbnails()
{
    if (!GetWorld())
    {
        return;
    }
    ModelThumbnails.Reset();

    // 阶段 1：先生成全部临时实例（远离场景的高空），等一拍再拍
    //（实例生成与拍照销毁的纯操作在 FThumbnailLifecycle，时间片编排留在本类）
    FThumbnailLifecycle::SpawnTempInstances(GetWorld(), DiscoveredClasses, TempInstances);
    // 人物条目缩略图：同一套拍照流程
    FThumbnailLifecycle::SpawnTempInstances(GetWorld(), CharacterClasses, CharTempInstances);

    // BEIMING patch: 混合载具 —— 车辆条目缩略图：临时生成一辆 DefaultCar 蓝图实例。
    // C++ ACarPawn 类本身不带网格资产，BP 与 SimMode createVehiclePawn 同源
    // （settings pawn_paths["DefaultCar"].pawn_bp，未配置时 AirLib 有代码级默认值）
    CarTempInstance = nullptr;
    if (UClass* CarClass = TSoftClassPtr<APawn>(FSoftObjectPath(
            msr::airlib::AirSimSettings::singleton().pawn_paths.at("DefaultCar").pawn_bp.c_str()))
            .LoadSynchronous())
    {
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Params.ObjectFlags |= RF_Transient;
        CarTempInstance = GetWorld()->SpawnActor<AActor>(CarClass,
            FTransform(FVector(0.0, 0.0, 5000.0)), Params);
    }

    GetWorldTimerManager().SetTimer(ThumbnailTimer, this,
        &AControlTargetSwitcher::CapturePendingThumbnails, 0.2f, false);
}

void AControlTargetSwitcher::CapturePendingThumbnails()
{
    // 阶段 2：逐个拍照、销毁临时实例，再把结果刷进菜单
    FThumbnailLifecycle::CaptureAndDestroyAll(TempInstances, ModelThumbnails);
    for (int32 i = 0; i < ModelThumbnails.Num(); ++i)
    {
        if (MenuWidget)
        {
            MenuWidget->SetEntryThumbnail(i, ModelThumbnails[i]);
        }
    }
    TempInstances.Reset();

    // 人物条目缩略图（面板预览复用同一份 RT，菜单条目缩略图与之同源）
    FThumbnailLifecycle::CaptureAndDestroyAll(CharTempInstances, CharacterThumbnails);
    for (int32 i = 0; i < CharacterThumbnails.Num(); ++i)
    {
        if (MenuWidget)
        {
            MenuWidget->SetCharacterThumbnail(i, CharacterThumbnails[i]);
        }
    }
    CharTempInstances.Reset();

    // BEIMING patch: 混合载具 —— 车辆条目缩略图：与机型/人物同一拍照流程，拍完即销毁
    UTexture* VehicleThumbnail = CarTempInstance
        ? FPawnThumbnailService::CaptureThumbnail(CarTempInstance) : nullptr;
    if (CarTempInstance)
    {
        CarTempInstance->Destroy();
        CarTempInstance = nullptr;
    }
    if (MenuWidget && VehicleThumbnail)
    {
        MenuWidget->SetVehicleThumbnail(0, VehicleThumbnail);
    }
}

void AControlTargetSwitcher::CreateWidgetInternal()
{
    if (!MenuWidget)
    {
        MenuWidget = CreateWidget<UControlTargetSwitchWidget>(GetWorld(), UControlTargetSwitchWidget::StaticClass());
    }
    if (!MenuWidget)
    {
        UE_LOG(LogTemp, Warning, TEXT("ControlSwitcher: 机型选择菜单创建失败"));
        return;
    }

    MenuWidget->BuildMenu(DisplayNames, CharacterNames);
    // BEIMING patch: 混合载具 —— 车辆类别固定条目（点击时按需生成/复用 ACarPawn）
    MenuWidget->SetVehicleEntries({ VehicleDisplayName });
    MenuWidget->OnModelPicked.AddDynamic(this, &AControlTargetSwitcher::ApplyModel);
    MenuWidget->OnSettingsRequested.AddDynamic(this, &AControlTargetSwitcher::OpenSettingsPanel);
    MenuWidget->OnMenuToggled.AddDynamic(this, &AControlTargetSwitcher::OnMenuToggled);
    // 页签点击只切换菜单显示（Widget 内部处理），不直接切操控对象；
    // 实际切换只发生在点击具体条目时（与机型一致的交互）
    MenuWidget->OnCharacterPicked.AddDynamic(this, &AControlTargetSwitcher::OnCharacterPicked);
    MenuWidget->OnCharacterInventoryRequested.AddDynamic(this, &AControlTargetSwitcher::OnCharacterInventoryRequested);
    MenuWidget->OnVehiclePicked.AddDynamic(this, &AControlTargetSwitcher::OnVehiclePicked);
    // 填充各机型的介绍与参数（悬停弹窗内容），未配置的机型由控件内部兜底
    for (int32 i = 0; i < DisplayNames.Num(); ++i)
    {
        if (const FDroneModelInfo* Info = ModelInfos.Find(DisplayNames[i]))
        {
            MenuWidget->SetEntryInfo(i, *Info);
        }
    }
    MenuWidget->AddToViewport(100);
}

void AControlTargetSwitcher::BindTabKey()
{
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    if (PC && PC->InputComponent)
    {
        PC->InputComponent->BindKey(EKeys::Tab, IE_Pressed, this, &AControlTargetSwitcher::ToggleMenu);
        // ESC：收起展开中的机型菜单（settings.json 配置面板随 OnMenuToggled 联动收起）
        PC->InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &AControlTargetSwitcher::CloseMenu);
    }
    else
    {
        // PlayerController 尚未就绪时稍后重试
        GetWorldTimerManager().SetTimer(TabBindRetryTimer, this,
            &AControlTargetSwitcher::BindTabKey, 1.0f, false);
    }
}

void AControlTargetSwitcher::ToggleMenu()
{
    // 镜头列表开着：先丝滑收起（两面板同位置互斥，V/Tab 各自展开时先收对方）
    if (ACameraPiPManager* Pip = FindPiPManager())
    {
        Pip->CloseCameraMenu();
    }
    // 兜底：首次打开菜单前若同步重试还没等到 Pawn，此时 Pawn 必然已就绪，做最后一次同步
    if (!bInitialSelectionSynced)
    {
        GetWorldTimerManager().ClearTimer(SyncSelectionTimer);
        if (MenuWidget)
        {
            MenuWidget->HighlightSelected(FindDronePawn() ? GetCurrentModelIndex() : -1);
        }
        bInitialSelectionSynced = true;
    }
    if (MenuWidget)
    {
        MenuWidget->ToggleMenu();
    }
}

bool AControlTargetSwitcher::IsMenuOpen() const
{
    return MenuWidget && MenuWidget->IsOpen();
}

void AControlTargetSwitcher::CloseMenu()
{
    if (InventoryWidget && InventoryWidget->IsPanelOpen())
    {
        InventoryWidget->ClosePanel();
    }
    if (IsMenuOpen() && MenuWidget)
    {
        MenuWidget->ToggleMenu();
    }
}

void AControlTargetSwitcher::SyncInitialSelection()
{
    if (FindDronePawn())
    {
        // 根据场景中实际飞行的机型同步初始选中态（选中项不可点击）。
        // 仅此处从 Pawn 类推断一次，之后以 ApplyModel 的显式跟踪为准
        CurrentModelIndex = FSwitchTargetDiscovery::InferModelIndex(FindDronePawn(), DiscoveredClasses);
        if (MenuWidget)
        {
            MenuWidget->HighlightSelected(GetCurrentModelIndex());
        }
        bInitialSelectionSynced = true;
        return;
    }

    // Pawn 未就绪（AirSim 延迟生成），稍后重试
    if (++SyncSelectionAttempts >= MaxSyncAttempts)
    {
        if (MenuWidget)
        {
            MenuWidget->HighlightSelected(-1);
        }
        bInitialSelectionSynced = true;
        UE_LOG(LogTemp, Warning, TEXT("ControlSwitcher: 等待 %d 次仍未找到 AFlyingPawn，初始选中态未同步"),
            MaxSyncAttempts);
        return;
    }
    GetWorldTimerManager().SetTimer(SyncSelectionTimer, this,
        &AControlTargetSwitcher::SyncInitialSelection, 0.5f, false);
}

AFlyingPawn* AControlTargetSwitcher::FindDronePawn() const
{
    for (TActorIterator<AFlyingPawn> It(GetWorld()); It; ++It)
    {
        return *It;
    }
    return nullptr;
}

int32 AControlTargetSwitcher::GetCurrentModelIndex() const
{
    // BEIMING：外观切换只换网格/材质、不换 Pawn 类，且机型蓝图派生自默认机型
    // 蓝图时 IsChildOf 会把一切 Pawn 都判成第 0 项（默认机型）→"重复选择当前
    // 机型"早退，永远切不回默认。故运行期一律以此处显式跟踪值为准
    return CurrentModelIndex;
}

bool AControlTargetSwitcher::ApplyModelAppearance(const FString& ModelName)
{
    // 按显示名定位机型条目（配置面板传来的就是菜单显示名）
    const int32 Index = DisplayNames.IndexOfByKey(ModelName);
    if (Index == INDEX_NONE || !DiscoveredClasses.IsValidIndex(Index))
    {
        return false;
    }
    // 目标即当前机型：仅同步高亮，不重复换装
    if (Index == GetCurrentModelIndex())
    {
        if (MenuWidget)
        {
            MenuWidget->HighlightSelected(Index);
        }
        return true;
    }
    AFlyingPawn* Pawn = FindDronePawn();
    if (!Pawn)
    {
        UE_LOG(LogTemp, Warning, TEXT("ControlSwitcher: 场景中没有 AFlyingPawn，无法联动切换外观"));
        return false;
    }
    UClass* ModelClass = DiscoveredClasses[Index].LoadSynchronous();
    if (!ModelClass)
    {
        UE_LOG(LogTemp, Warning, TEXT("ControlSwitcher: 机型类加载失败（%s）"), *ModelName);
        return false;
    }
    FDroneAppearanceApplier::Apply(Pawn, ModelClass, GetWorld());
    CurrentModelIndex = Index;
    if (MenuWidget)
    {
        MenuWidget->HighlightSelected(Index);
    }
    if (GEngine)
    {
        GEngine->AddOnScreenDebugMessage((uint64)GetUniqueID() + Index + 2, 3.f, FColor::Green,
            FString::Printf(TEXT("配置已保存，外观已切换为 %s"), *ModelName));
    }
    UE_LOG(LogTemp, Log, TEXT("ControlSwitcher: 配置保存联动，外观已切换为 %s"), *ModelName);
    return true;
}

void AControlTargetSwitcher::OpenSettingsPanel(int32 ModelIndex)
{
    // 配置面板回读/写回/保存重建全部落在 HUD 的"生效 settings 文件"上（而非点击的机型），
    // 所以打开面板前先把生效文件指向目标机型的配置文件：
    //   - 存在 settings_<机型>.json → 面板编辑机型专属文件，保存重建即重建该机型
    //   - 不存在 → 面板编辑默认 settings_drone.json（与机型切换的回退逻辑一致）
    // 注意：此处只改文件名、不重建 SimMode（正在飞的载具不受影响），
    // 实际重建延迟到"保存并重建"或下次机型切换时发生
    const FString PreferEntryName = DisplayNames.IsValidIndex(ModelIndex)
        ? DisplayNames[ModelIndex] : FString();
    if (!PreferEntryName.IsEmpty())
    {
        const FString TargetFile = FSettingsFileSwitcher::ResolveSettingsFileName(PreferEntryName);
        bool bSwitched = false;
        for (TActorIterator<ASimHUD> It(GetWorld()); It; ++It)
        {
            if (!It->GetActiveSettingsFileName().Equals(TargetFile, ESearchCase::IgnoreCase))
            {
                It->SetActiveSettingsFileName(TargetFile);
                UE_LOG(LogTemp, Log, TEXT("ControlSwitcher: 配置面板生效文件切换为 %s（机型 %s）"),
                    *TargetFile, *PreferEntryName);
            }
            bSwitched = true;
            break;
        }
        if (!bSwitched)
        {
            UE_LOG(LogTemp, Warning, TEXT("ControlSwitcher: 未找到 SimHUD，配置面板仍编辑当前生效文件"));
        }
    }

    // 保持机型菜单展开，直接唤出居中的仿真配置面板，并尝试选中该机型对应的载具配置条目
    // （配置面板由 SimConfigManager 在 BeginPlay 创建，GameMode 同一批生成，必然已就绪）
    for (TActorIterator<ASimConfigManager> It(GetWorld()); It; ++It)
    {
        It->OpenSettingsPanel(PreferEntryName);
        return;
    }
    UE_LOG(LogTemp, Warning, TEXT("ControlSwitcher: 未找到 SimConfigManager，无法打开仿真配置面板"));
}

void AControlTargetSwitcher::NotifyExternalMenuToggled(bool bOpen)
{
    // 镜头菜单与 Tab 菜单同一输入模式规则：任一菜单展开且处于人物操控态时
    // 显示光标，两者都收起后恢复鼠标捕获（第三人称转视角）
    if (ActiveCategory == EControlCategory::Character)
    {
        if (ABeimingSimPlayerController* MyPC = Cast<ABeimingSimPlayerController>(GetWorld()->GetFirstPlayerController()))
        {
            if (bOpen || IsMenuOpen())
            {
                MyPC->ApplyCharacterMenuInputMode();
            }
            else
            {
                MyPC->ApplyCharacterControlInputMode();
            }
        }
    }
}

bool AControlTargetSwitcher::IsPiPMenuOpen() const
{
    const ACameraPiPManager* Pip = PiPManagerRef.Get();
    return Pip && Pip->IsCameraMenuOpen();
}

ACameraPiPManager* AControlTargetSwitcher::FindPiPManager()
{
    if (!PiPManagerRef)
    {
        for (TActorIterator<ACameraPiPManager> It(GetWorld()); It; ++It)
        {
            PiPManagerRef = *It;
            break;
        }
    }
    return PiPManagerRef.Get();
}

void AControlTargetSwitcher::OnMenuToggled(bool bOpen)
{
    // 菜单收起时联动关闭装备/背包面板（与 settings.json 配置面板同策略：仅随菜单存在）
    if (!bOpen)
    {
        CloseInventoryPanel();
    }
    // 人物操控态下切换输入模式：菜单展开需要光标点击条目，
    // 收起后若镜头监视菜单也未展开则恢复鼠标捕获（第三人称转视角）
    if (ActiveCategory == EControlCategory::Character)
    {
        if (ABeimingSimPlayerController* MyPC = Cast<ABeimingSimPlayerController>(GetWorld()->GetFirstPlayerController()))
        {
            if (bOpen)
            {
                MyPC->ApplyCharacterMenuInputMode();
            }
            else if (!IsPiPMenuOpen())
            {
                MyPC->ApplyCharacterControlInputMode();
            }
        }
    }

    // 菜单收起（Tab 关闭或点击机型后自动收起）时，联动关闭居中的 settings 配置面板
    if (!bOpen)
    {
        for (TActorIterator<ASimConfigManager> It(GetWorld()); It; ++It)
        {
            It->CloseSettingsPanel();
            return;
        }
    }
}

void AControlTargetSwitcher::ApplyModel(int32 Index)
{
    if (!DiscoveredClasses.IsValidIndex(Index))
    {
        return;
    }
    // 当前不在无人机类别（人物/车辆操控中）：先切回无人机操控再处理机型
    bool bSwitchedBack = false;
    if (ActiveCategory != EControlCategory::Drone)
    {
        SwitchToDrone();
        bSwitchedBack = true;
    }
    // 重复选择当前机型：仅切回操控，不重复换装/重建 SimMode/重置仿真
    if (Index == GetCurrentModelIndex())
    {
        if (bSwitchedBack && GEngine)
        {
            GEngine->AddOnScreenDebugMessage((uint64)GetUniqueID() + 101, 3.f, FColor::Green,
                TEXT("已切换回无人机操控"));
        }
        return;
    }
    AFlyingPawn* Pawn = FindDronePawn();
    if (!Pawn)
    {
        UE_LOG(LogTemp, Warning, TEXT("ControlSwitcher: 场景中没有 AFlyingPawn，无法切换外观"));
        return;
    }
    UClass* ModelClass = DiscoveredClasses[Index].LoadSynchronous();
    if (!ModelClass)
    {
        UE_LOG(LogTemp, Warning, TEXT("ControlSwitcher: 机型类加载失败"));
        return;
    }
    FDroneAppearanceApplier::Apply(Pawn, ModelClass, GetWorld());
    // 显式跟踪当前机型（外观切换不换 Pawn 类，不能靠类推断，见 GetCurrentModelIndex）
    CurrentModelIndex = Index;
    const FString Name = DisplayNames.IsValidIndex(Index) ? DisplayNames[Index]
        : DiscoveredClasses[Index].ToSoftObjectPath().GetAssetName();
    // BEIMING hotswap: 开关置 1 走机身热换装路线（原地替换物理参数/传感器/相机灯光，
    // PX4 断开重连 + 位姿回起飞点，无 SimMode 重建、无卡顿）；
    // 开关为 0 时沿用旧重建路线（回退手段，稳定路径）
    if (IsHotSwapEnabled())
    {
        if (!FDroneAirframeHotSwap::SwapToModel(GetWorld(), Name))
        {
            UE_LOG(LogTemp, Warning, TEXT("ControlSwitcher: 机型 %s 热换装失败，仅完成外观切换"), *Name);
        }
    }
    else
    {
        // 换外观后按机型切换 settings 文件并整体重置（等效重新点击 Play）：
        // 存在 settings_<机型>.json 时传感器/PhysicsParams 等按新机型配置重建生效
        FSettingsFileSwitcher SettingsSwitcher(GetWorld());
        if (SettingsSwitcher.SwitchModelSettings(Name))
        {
            // 重建会卡顿（旧 SimMode 销毁 + 强 GC）：先亮出转圈提示框，重建完成后自动淡出
            for (TActorIterator<ASimConfigManager> It(GetWorld()); It; ++It)
            {
                It->BeginRebuildNotify();
                break;
            }
            // SimHUD 重建第二阶段延迟 0.5s，整体重置延后到 1.0s 确保落在新 SimMode 创建后
            GetWorldTimerManager().SetTimer(ModelSettingsResetTimer,
                FTimerDelegate::CreateWeakLambda(this, [this]()
                {
                    FSettingsFileSwitcher::ResetSimulation(GetWorld());
                }), 1.0f, false);
        }
    }
    if (MenuWidget)
    {
        MenuWidget->HighlightSelected(Index);
    }

    if (GEngine)
    {
        GEngine->AddOnScreenDebugMessage((uint64)GetUniqueID() + Index + 1, 3.f, FColor::Green,
            FString::Printf(TEXT("外观已切换为 %s"), *Name));
    }
    UE_LOG(LogTemp, Log, TEXT("ControlSwitcher: 外观已切换为 %s"), *Name);
}

void AControlTargetSwitcher::OnCharacterInventoryRequested(int32 Index)
{
    if (!CharacterNames.IsValidIndex(Index))
    {
        return;
    }
    if (!InventoryWidget)
    {
        InventoryWidget = CreateWidget<UCharacterInventoryWidget>(GetWorld(), UCharacterInventoryWidget::StaticClass());
    }
    if (!InventoryWidget)
    {
        UE_LOG(LogTemp, Warning, TEXT("ControlSwitcher: 人物装备/背包面板创建失败"));
        return;
    }
    // 接口阶段：面板只负责展示与点击广播，装备/卸装逻辑由后续 InventoryService 实现
    UTexture* Preview = CharacterThumbnails.IsValidIndex(Index) ? CharacterThumbnails[Index].Get() : nullptr;
    InventoryWidget->OpenPanel(CharacterNames[Index], Preview);
}

void AControlTargetSwitcher::CloseInventoryPanel()
{
    if (InventoryWidget && InventoryWidget->IsPanelOpen())
    {
        InventoryWidget->ClosePanel();
    }
}

void AControlTargetSwitcher::OnCharacterPicked(int32 Index)
{
    // 已在操控该人物时重复点击直接忽略
    if (ActiveCategory == EControlCategory::Character && Index == ActiveCharIndex)
    {
        return;
    }
    SwitchToCharacter(Index);
}

void AControlTargetSwitcher::SwitchToCharacter(int32 Index)
{
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    // 人物 Pawn 的生成/复用（含出生点计算）在 FCharacterSpawnService；
    // 已生成的常驻 Pawn 由本类 UPROPERTY 数组保活
    APawn* Target = FCharacterSpawnService::EnsureCharacterPawn(GetWorld(), Index,
        CharacterClasses, CharacterNames, SpawnedCharacters, FindDronePawn());
    if (!PC || !Target)
    {
        return;
    }

    // 从无人机切来时记录当前视图模式（如 SpringArmChase 追拍），切回时原样恢复。
    // 注意：Possession 只影响"谁吃键盘鼠标"，AirSim 的 RPC API/地面站控制
    // 走 PawnSimApi 路线，全程不受影响——无人机原地待命
    ABeimingSimPlayerController* MyPC = Cast<ABeimingSimPlayerController>(PC);
    if (MyPC && ActiveCategory != EControlCategory::Character)
    {
        MyPC->CaptureDirectorViewMode();
    }
    // 从车辆切来时关闭车载相机的屏幕显示（切走后不再占渲染）
    if (VehicleViewCamera)
    {
        VehicleViewCamera->disableMain();
        VehicleViewCamera = nullptr;
    }
    PC->Possess(Target);
    // 人物自带 SpringArm 相机组件（C++ 类）或蓝图相机，ViewTarget 指向 Pawn 即用其相机
    PC->SetViewTarget(Target);
    if (MyPC)
    {
        MyPC->ApplyCharacterControlInputMode();
    }

    ActiveCategory = EControlCategory::Character;
    ActiveCharIndex = Index;
    if (MenuWidget)
    {
        MenuWidget->SetCategory(1);
        MenuWidget->HighlightCharacter(Index);
    }

    const FString& Name = CharacterNames.IsValidIndex(Index) ? CharacterNames[Index] : TEXT("人物");
    if (GEngine)
    {
        GEngine->AddOnScreenDebugMessage((uint64)GetUniqueID() + 100, 3.f, FColor::Green,
            FString::Printf(TEXT("已切换到人物操控：%s（无人机原地待命，地面站控制不受影响）"), *Name));
    }
    UE_LOG(LogTemp, Log, TEXT("ControlSwitcher: 已切换到人物操控：%s"), *Name);
}

ACarPawn* AControlTargetSwitcher::FindCarPawn() const
{
    for (TActorIterator<ACarPawn> It(GetWorld()); It; ++It)
    {
        return *It;
    }
    return nullptr;
}

APIPCamera* AControlTargetSwitcher::GetCarViewCamera(ACarPawn* Car) const
{
    if (!Car)
    {
        return nullptr;
    }
    // 优先驾驶位相机（车内视角），依次回退前中/后中车载相机
    const auto Cameras = Car->getCameras();
    APIPCamera* Cam = Cameras.findOrDefault("driver", nullptr);
    if (!Cam)
    {
        Cam = Cameras.findOrDefault("front_center", nullptr);
    }
    if (!Cam)
    {
        Cam = Cameras.findOrDefault("back_center", nullptr);
    }
    return Cam;
}

void AControlTargetSwitcher::OnVehiclePicked(int32 Index)
{
    // 车辆类别目前只有固定条目（Index 恒 0）；重复点击当前车辆仅重新高亮
    if (ActiveCategory == EControlCategory::Vehicle)
    {
        return;
    }
    SwitchToVehicle();
}

void AControlTargetSwitcher::SwitchToVehicle()
{
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    if (!PC)
    {
        return;
    }
    // 切走前记录当前相机视图模式（如 SpringArmChase 追拍），切回无人机时原样恢复；
    // 注意必须先记录再改 ActiveCategory，否则下方 PossessVehicle 会因类别判断跳过记录
    if (ABeimingSimPlayerController* MyPC = Cast<ABeimingSimPlayerController>(PC))
    {
        if (ActiveCategory != EControlCategory::Vehicle)
        {
            MyPC->CaptureDirectorViewMode();
        }
    }

    // BEIMING patch: 车辆配置文件路线 —— Documents/AirSim/settings_car.json 存在时，
    // 点击车辆先把生效 settings 文件切过去并重建 SimMode（车按文件里的 Vehicles
    // 条目生成，传感器/相机随文件生效），1.0s 后在新 SimMode 上接管；
    // 文件不存在则保持运行时生成路线（createVehicleAtRuntime 用默认配置现场生成）
    if (FSettingsFileSwitcher::ModelSettingsFileExists(VehicleSettingsKey))
    {
        FSettingsFileSwitcher Switcher(GetWorld());
        if (Switcher.SwitchModelSettings(VehicleSettingsKey))
        {
            // 重建会卡顿（旧 SimMode 销毁 + 强 GC）：先亮出转圈提示框，重建完成后自动淡出
            for (TActorIterator<ASimConfigManager> It(GetWorld()); It; ++It)
            {
                It->BeginRebuildNotify();
                break;
            }
            // 先把菜单与高亮切到车辆类别（接管延迟到重建完成后，见 FinishVehicleSwitch）
            ActiveCategory = EControlCategory::Vehicle;
            if (MenuWidget)
            {
                MenuWidget->SetCategory(2);
                MenuWidget->HighlightVehicle(0);
            }
            // SimHUD 重建第二阶段延迟 0.5s，接管延后到 1.0s 确保落在新 SimMode 创建后
            GetWorldTimerManager().SetTimer(ModelSettingsResetTimer,
                FTimerDelegate::CreateWeakLambda(this, [this]()
                {
                    FSettingsFileSwitcher::ResetSimulation(GetWorld());
                    FinishVehicleSwitch();
                }), 1.0f, false);
            return;
        }
        // 生效文件已是 settings_car.json（如重复点击车辆）：跳过重建，直接接管
    }

    // 运行时生成路线：找车（无则现场生成）后立即接管
    ACarPawn* Car = nullptr;
    if (!EnsureCarPawn(Car))
    {
        return;
    }
    PossessVehicle(Car);
}

bool AControlTargetSwitcher::EnsureCarPawn(ACarPawn*& OutCar)
{
    OutCar = FindCarPawn();
    if (OutCar)
    {
        return true;
    }
    // 场景无车：通过 SimMode 运行时生成一辆 PhysXCar（settings 单例与
    // ApiProvider 同步登记，RPC API 立即可用，flylab 可直接接管）。
    // 出生点取无人机位置旁的地面上方一点，避免与障碍重叠；找不到 SimMode
    // （尚未初始化）时报错返回，下次点击重试
    ASimModeBase* SimMode = nullptr;
    for (TActorIterator<ASimModeBase> It(GetWorld()); It; ++It)
    {
        SimMode = *It;
        break;
    }
    if (!SimMode)
    {
        UE_LOG(LogTemp, Warning, TEXT("ControlSwitcher: 未找到 SimMode，无法生成车辆，请稍后重试"));
        return false;
    }
    msr::airlib::Pose SpawnPose;
    if (AFlyingPawn* Drone = FindDronePawn())
    {
        const auto& Ned = SimMode->getGlobalNedTransform();
        // 无人机后方 8m、离地 2m（NED z 向下为正），朝向与无人机一致偏 180°
        const FVector Back = Drone->GetActorLocation()
            - Drone->GetActorForwardVector() * 800.f + FVector(0, 0, 200.f);
        SpawnPose.position = Ned.toGlobalNed(Back);
        const auto& DronePose = Ned.toGlobalNed(Drone->GetActorTransform());
        SpawnPose.orientation = DronePose.orientation;
    }
    const std::string VehicleName = TCHAR_TO_UTF8(*VehicleSpawnName);
    if (!SimMode->createVehicleAtRuntime(VehicleName, "physxcar", SpawnPose, ""))
    {
        UE_LOG(LogTemp, Warning, TEXT("ControlSwitcher: 车辆 %s 生成失败（查看 AirSim 日志）"),
            *VehicleSpawnName);
        return false;
    }
    OutCar = FindCarPawn();
    if (!OutCar)
    {
        // createVehicleAtRuntime 同步生成 Pawn，到这里必然存在
        UE_LOG(LogTemp, Warning, TEXT("ControlSwitcher: 车辆已登记但未找到 ACarPawn"));
        return false;
    }
    UE_LOG(LogTemp, Log, TEXT("ControlSwitcher: 已生成车辆 %s（physxcar）"), *VehicleSpawnName);
    return true;
}

void AControlTargetSwitcher::FinishVehicleSwitch()
{
    // 重建后的接管阶段：车已按 settings_car.json 的 Vehicles 条目随 SimMode 生成；
    // 文件里没配车或名字对不上时兜底现场生成
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    if (!PC)
    {
        return;
    }
    ACarPawn* Car = nullptr;
    if (!EnsureCarPawn(Car))
    {
        return;
    }
    PossessVehicle(Car);
}

void AControlTargetSwitcher::PossessVehicle(ACarPawn* Car)
{
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    if (!PC || !Car)
    {
        return;
    }
    // 跨类别切换统一走 Possession：车常驻场景，无人机/地面站控制不受影响。
    // 视图模式记录已在 SwitchToVehicle 入口完成（须先于 ActiveCategory 修改）
    ABeimingSimPlayerController* MyPC = Cast<ABeimingSimPlayerController>(PC);
    PC->Possess(Car);
    // 视角用车载相机（驾驶位优先）：ViewTarget 指向 APIPCamera 并打开屏幕显示；
    // 切走时在 SwitchToDrone/SwitchToCharacter 关掉，避免双重渲染
    if (APIPCamera* Cam = GetCarViewCamera(Car))
    {
        Cam->showToScreen();
        PC->SetViewTarget(Cam);
        VehicleViewCamera = Cam;
    }
    else
    {
        PC->SetViewTarget(Car);
        VehicleViewCamera = nullptr;
    }
    if (MyPC)
    {
        // 与无人机操控同态：光标可见、可点面板，WASD 照常进入车辆输入组件
        MyPC->ApplyVehicleIdleInputMode();
    }

    ActiveCategory = EControlCategory::Vehicle;
    if (MenuWidget)
    {
        MenuWidget->SetCategory(2);
        MenuWidget->HighlightVehicle(0);
    }

    if (GEngine)
    {
        GEngine->AddOnScreenDebugMessage((uint64)GetUniqueID() + 102, 3.f, FColor::Green,
            TEXT("已切换到车辆操控（WASD 驾驶；无人机原地待命，地面站控制不受影响）"));
    }
    UE_LOG(LogTemp, Log, TEXT("ControlSwitcher: 已切换到车辆操控"));
}

void AControlTargetSwitcher::SwitchToDrone()
{
    if (ActiveCategory == EControlCategory::Drone)
    {
        return;
    }
    // 从车辆切回时关闭车载相机的屏幕显示（切走后不再占渲染）
    if (VehicleViewCamera)
    {
        VehicleViewCamera->disableMain();
        VehicleViewCamera = nullptr;
    }
    // 从车辆切回：把 HUD 生效 settings 文件指回当前机型的配置文件
    // （点击车辆时可能已切到 settings_car.json；此处仅改文件名不重建，
    // 后续机型热换装与配置面板读写按机型文件进行）
    if (ActiveCategory == EControlCategory::Vehicle && DisplayNames.IsValidIndex(GetCurrentModelIndex()))
    {
        const FString& ModelName = DisplayNames[GetCurrentModelIndex()];
        const FString DroneFile = FSettingsFileSwitcher::ResolveSettingsFileName(ModelName);
        for (TActorIterator<ASimHUD> It(GetWorld()); It; ++It)
        {
            if (!It->GetActiveSettingsFileName().Equals(DroneFile, ESearchCase::IgnoreCase))
            {
                It->SetActiveSettingsFileName(DroneFile);
                UE_LOG(LogTemp, Log, TEXT("ControlSwitcher: 生效 settings 文件切回 %s（机型 %s）"),
                    *DroneFile, *ModelName);
            }
            break;
        }
    }
    AFlyingPawn* Drone = FindDronePawn();
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    if (!Drone || !PC)
    {
        UE_LOG(LogTemp, Warning, TEXT("ControlSwitcher: 未找到无人机 Pawn，无法切回无人机操控"));
        return;
    }

    ABeimingSimPlayerController* MyPC = Cast<ABeimingSimPlayerController>(PC);
    PC->Possess(Drone);
    if (MyPC)
    {
        // 恢复切入人物前的视图模式（追拍/FPV 等），再恢复载具空闲输入态
        MyPC->RestoreDirectorViewMode();
        MyPC->ApplyVehicleIdleInputMode();
    }
    else
    {
        PC->SetViewTarget(Drone);
    }

    ActiveCategory = EControlCategory::Drone;
    if (MenuWidget)
    {
        MenuWidget->SetCategory(0);
        MenuWidget->HighlightSelected(GetCurrentModelIndex());
    }

    if (GEngine)
    {
        GEngine->AddOnScreenDebugMessage((uint64)GetUniqueID() + 101, 3.f, FColor::Green,
            TEXT("已切换回无人机操控"));
    }
    UE_LOG(LogTemp, Log, TEXT("ControlSwitcher: 已切换回无人机操控"));
}
