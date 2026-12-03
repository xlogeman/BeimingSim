#include "ControlTargetSwitcher.h"
#include "Drone/UI/ControlTargetSwitchWidget.h"
#include "Character/UI/CharacterInventoryWidget.h"
#include "Drone/Services/SwitchTargetDiscovery.h"
#include "Drone/Services/DroneAppearanceApplier.h"
#include "Drone/Services/PawnThumbnailService.h"
// BEIMING hotswap: 机身热换装路线（beiming.HotSwapEnabled=1 时使用）
#include "Drone/Services/DroneAirframeHotSwap.h"
#include "Drone/Services/DroneSettingsSwitcher.h"
#include "Character/Services/CharacterAssetPrewarmer.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Components/InputComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "Blueprint/UserWidget.h"
#include "Engine/TextureRenderTarget2D.h"
#include "TimerManager.h"

// AirSim 多旋翼 Pawn（跨类别切换时判定是否切回无人机）
#include "Vehicles/Multirotor/FlyingPawn.h"
// 仿真配置管理器：菜单内"仿真设置"按钮唤出其居中配置面板
#include "Config/SimConfigManager.h"
// 自研 PlayerController：跨类别切换时记录/恢复相机视图模式与输入模式
#include "Core/BeimingSimPlayerController.h"
// AirSim SimHUD：配置面板打开前切换"生效 settings 文件"
#include "SimHUD/SimHUD.h"

// BEIMING hotswap: 机型切换路线开关（第 0 步打底）。
// 0 = 重建路线（默认，现状）；1 = 机身热换装路线（分步实现中，未接线时
// 置 1 仅打日志并回退重建）。后续每步实现都以本开关作为统一回退手段。
TAutoConsoleVariable<int32> CVarBeimingHotSwapEnabled(
    TEXT("beiming.HotSwapEnabled"),
    0,
    TEXT("机型切换路线：0=重建 SimMode（默认），1=机身热换装（实现中）"));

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

    // 阶段 1：先生成全部临时实例（远离场景的高空），等一拍再拍，
    // 避免同帧生成+拍照时网格渲染代理尚未就绪拍到黑图
    TempInstances.Reset();
    const FVector SpawnLoc(0.0, 0.0, 5000.0);
    for (int32 i = 0; i < DiscoveredClasses.Num(); ++i)
    {
        AActor* Source = nullptr;
        UClass* ModelClass = DiscoveredClasses[i].LoadSynchronous();
        if (ModelClass)
        {
            FActorSpawnParameters Params;
            Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            Params.ObjectFlags |= RF_Transient;
            Source = GetWorld()->SpawnActor<AActor>(ModelClass, FTransform(SpawnLoc), Params);
        }
        TempInstances.Add(Source);
    }

    // 人物条目缩略图：同一套拍照流程
    CharTempInstances.Reset();
    for (int32 i = 0; i < CharacterClasses.Num(); ++i)
    {
        AActor* Source = nullptr;
        UClass* CharClass = CharacterClasses[i].LoadSynchronous();
        if (CharClass)
        {
            FActorSpawnParameters Params;
            Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            Params.ObjectFlags |= RF_Transient;
            Source = GetWorld()->SpawnActor<AActor>(CharClass, FTransform(SpawnLoc), Params);
        }
        CharTempInstances.Add(Source);
    }

    GetWorldTimerManager().SetTimer(ThumbnailTimer, this,
        &AControlTargetSwitcher::CapturePendingThumbnails, 0.2f, false);
}

void AControlTargetSwitcher::CapturePendingThumbnails()
{
    // 阶段 2：逐个拍照、销毁临时实例并更新菜单
    for (int32 i = 0; i < TempInstances.Num(); ++i)
    {
        UTextureRenderTarget2D* Thumb = nullptr;
        if (TempInstances[i])
        {
            Thumb = FPawnThumbnailService::CaptureThumbnail(TempInstances[i]);
            TempInstances[i]->Destroy();
        }
        ModelThumbnails.Add(Thumb);
        if (MenuWidget)
        {
            MenuWidget->SetEntryThumbnail(i, Thumb);
        }
    }
    TempInstances.Reset();

    // 人物条目缩略图
    for (int32 i = 0; i < CharTempInstances.Num(); ++i)
    {
        UTextureRenderTarget2D* CharThumb = nullptr;
        if (CharTempInstances[i])
        {
            CharThumb = FPawnThumbnailService::CaptureThumbnail(CharTempInstances[i]);
            CharTempInstances[i]->Destroy();
        }
        // 面板预览复用同一份 RT（菜单条目缩略图与之同源）
        if (!CharacterThumbnails.IsValidIndex(i))
        {
            CharacterThumbnails.SetNum(i + 1);
        }
        CharacterThumbnails[i] = CharThumb;
        if (MenuWidget)
        {
            MenuWidget->SetCharacterThumbnail(i, CharThumb);
        }
    }
    CharTempInstances.Reset();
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
    MenuWidget->OnModelPicked.AddDynamic(this, &AControlTargetSwitcher::ApplyModel);
    MenuWidget->OnSettingsRequested.AddDynamic(this, &AControlTargetSwitcher::OpenSettingsPanel);
    MenuWidget->OnMenuToggled.AddDynamic(this, &AControlTargetSwitcher::OnMenuToggled);
    // 页签点击只切换菜单显示（Widget 内部处理），不直接切操控对象；
    // 实际切换只发生在点击具体条目时（与机型一致的交互）
    MenuWidget->OnCharacterPicked.AddDynamic(this, &AControlTargetSwitcher::OnCharacterPicked);
    MenuWidget->OnCharacterInventoryRequested.AddDynamic(this, &AControlTargetSwitcher::OnCharacterInventoryRequested);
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
        CurrentModelIndex = InferModelIndexFromClass();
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

int32 AControlTargetSwitcher::InferModelIndexFromClass() const
{
    const AFlyingPawn* Pawn = FindDronePawn();
    if (!Pawn)
    {
        return -1;
    }
    // 机型类仍是未加载的软引用，必须同步加载后才能比较
    // 1) 精确匹配：Pawn 类就是某机型的蓝图生成类（settings.json 指定的机型）
    for (int32 i = 0; i < DiscoveredClasses.Num(); ++i)
    {
        UClass* ModelClass = DiscoveredClasses[i].LoadSynchronous();
        if (ModelClass && Pawn->GetClass() == ModelClass)
        {
            return i;
        }
    }
    // 2) 派生匹配：机型蓝图互为派生链时 IsChildOf 会同时命中多项，取最派生的一项
    int32 Best = -1;
    for (int32 i = 0; i < DiscoveredClasses.Num(); ++i)
    {
        UClass* ModelClass = DiscoveredClasses[i].LoadSynchronous();
        if (ModelClass && Pawn->GetClass()->IsChildOf(ModelClass) &&
            (Best == -1 || ModelClass->IsChildOf(DiscoveredClasses[Best].LoadSynchronous())))
        {
            Best = i;
        }
    }
    return Best;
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
    //   - 不存在 → 面板编辑共用 settings.json（与机型切换的回退逻辑一致）
    // 注意：此处只改文件名、不重建 SimMode（正在飞的载具不受影响），
    // 实际重建延迟到"保存并重建"或下次机型切换时发生
    const FString PreferEntryName = DisplayNames.IsValidIndex(ModelIndex)
        ? DisplayNames[ModelIndex] : FString();
    if (!PreferEntryName.IsEmpty())
    {
        const FString TargetFile = FDroneSettingsSwitcher::ResolveSettingsFileName(PreferEntryName);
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

void AControlTargetSwitcher::OnMenuToggled(bool bOpen)
{
    // 菜单收起时联动关闭装备/背包面板（与 settings.json 配置面板同策略：仅随菜单存在）
    if (!bOpen)
    {
        CloseInventoryPanel();
    }
    // 人物操控态下切换输入模式：菜单展开需要光标点击条目，
    // 收起后恢复鼠标捕获（第三人称转视角）
    if (ActiveCategory == EControlCategory::Character)
    {
        if (ABeimingSimPlayerController* MyPC = Cast<ABeimingSimPlayerController>(GetWorld()->GetFirstPlayerController()))
        {
            if (bOpen)
            {
                MyPC->ApplyCharacterMenuInputMode();
            }
            else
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
        FDroneSettingsSwitcher SettingsSwitcher(GetWorld());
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
                    FDroneSettingsSwitcher::ResetSimulation(GetWorld());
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

APawn* AControlTargetSwitcher::EnsureCharacterPawn(int32 Index)
{
    if (!CharacterClasses.IsValidIndex(Index))
    {
        return nullptr;
    }
    if (IsValid(SpawnedCharacters[Index]))
    {
        return SpawnedCharacters[Index];
    }
    UClass* CharClass = CharacterClasses[Index].LoadSynchronous();
    if (!CharClass)
    {
        UE_LOG(LogTemp, Warning, TEXT("ControlSwitcher: 人物 %s 类加载失败"),
            *CharacterNames[Index]);
        return nullptr;
    }

    // 出生点：无人机正下方地面偏前方（切回时目视可确认无人机位置）；
    // 找不到无人机则用 PlayerStart。人物 Pawn 只生成一次，跨类别切换保留
    FVector BaseLoc = FVector::ZeroVector;
    FRotator BaseRot = FRotator::ZeroRotator;
    FCollisionQueryParams TraceParams(TEXT("DroneSwitcherCharacterSpawn"), false);
    if (AFlyingPawn* Drone = FindDronePawn())
    {
        BaseLoc = Drone->GetActorLocation();
        BaseRot = Drone->GetActorRotation();
        TraceParams.AddIgnoredActor(Drone);
    }
    else
    {
        for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
        {
            BaseLoc = It->GetActorLocation();
            BaseRot = It->GetActorRotation();
            break;
        }
    }
    FHitResult Hit;
    if (GetWorld()->LineTraceSingleByChannel(Hit, BaseLoc + FVector(0, 0, 3000),
        BaseLoc - FVector(0, 0, 30000), ECC_Visibility, TraceParams))
    {
        BaseLoc = Hit.ImpactPoint + FVector(0, 0, 110.f);
    }
    // 无人机前方偏移 2.5m，避免压在桨叶下方；多个人物沿侧向依次排开
    BaseLoc += BaseRot.RotateVector(FVector(250.f, 0.f, 0.f));
    BaseLoc += FVector(0.f, Index * 220.f, 0.f);

    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    APawn* Spawned = GetWorld()->SpawnActor<APawn>(CharClass, FTransform(BaseRot, BaseLoc), Params);
    SpawnedCharacters[Index] = Spawned;
    return Spawned;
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
    APawn* Target = EnsureCharacterPawn(Index);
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

void AControlTargetSwitcher::SwitchToDrone()
{
    if (ActiveCategory == EControlCategory::Drone)
    {
        return;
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
