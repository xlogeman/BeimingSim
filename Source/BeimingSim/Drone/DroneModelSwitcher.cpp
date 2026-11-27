#include "DroneModelSwitcher.h"
#include "Drone/DroneSwitchWidget.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Engine/Blueprint.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Modules/ModuleManager.h"
#include "Components/InputComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/Character.h"
#include "GameFramework/RotatingMovementComponent.h"
#include "Blueprint/UserWidget.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "TimerManager.h"

// AirSim 多旋翼 Pawn（Rotation0~3 旋翼组件由其蓝图定义）
#include "Vehicles/Multirotor/FlyingPawn.h"
// AirSim SimMode：提供 reset() 整体重置（回到初始位姿 + 飞控/物理重置）
#include "SimMode/SimModeBase.h"
// AirSim SimHUD：机型切换时覆盖其"生效 settings 文件名"并重建 SimMode
#include "SimHUD/SimHUD.h"
// AirLib：获取 Documents/AirSim 用户配置目录（与 settings.json 的默认落盘位置一致）
#include "common/Settings.hpp"
// 仿真配置管理器：菜单内"仿真设置"按钮唤出其居中配置面板
#include "Config/SimConfigManager.h"
// 自研 PlayerController：跨类别切换时记录/恢复相机视图模式与输入模式
#include "Core/BeimingSimPlayerController.h"
// 自研 C++ 人物：PrewarmCharacters 读取其 CDO 软引用外观资产预热
#include "Character/BeimingCharacter.h"
#include "Character/SciFiBeastCharacter.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace.h"

ADroneModelSwitcher::ADroneModelSwitcher()
{
    PrimaryActorTick.bCanEverTick = false;

    // 商城角色：纯 C++ 角色（无蓝图），登记后与默认人物一起常驻菜单
    ExtraCharacterClasses.Add(TEXT("/Script/BeimingSim.SciFiBeastCharacter"));
    ExtraCharacterDisplayNames.Add(TEXT("SciFi Beast"));
}

void ADroneModelSwitcher::BeginPlay()
{
    Super::BeginPlay();

    DiscoverModels();
    DiscoverCharacters();
    PrewarmCharacters();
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
        &ADroneModelSwitcher::GenerateThumbnails, 0.25f, false);
}

void ADroneModelSwitcher::DiscoverModels()
{
    DiscoveredClasses.Reset();
    DisplayNames.Reset();

    // 第 0 项固定为 AirSim 自带的默认机型（支持"切回默认"）。
    // 存的是蓝图生成的类（*_C）：UBlueprint 是编辑器专用类型，打包版无法加载，
    // 资产路径追加 "_C" 后即指向其 BlueprintGeneratedClass（编辑器/打包版均可加载）
    {
        FString ClassPath = DefaultPawnBlueprintPath;
        if (!ClassPath.EndsWith(TEXT("_C")))
        {
            ClassPath += TEXT("_C");
        }
        DiscoveredClasses.Add(TSoftClassPtr<AFlyingPawn>(FSoftObjectPath(ClassPath)));
        DisplayNames.Add(DefaultModelName);
    }

    IAssetRegistry* Registry = nullptr;
    if (FModuleManager::Get().IsModuleLoaded("AssetRegistry"))
    {
        Registry = &FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
    }
    if (!Registry)
    {
        UE_LOG(LogTemp, Warning, TEXT("DroneSwitcher: AssetRegistry 不可用，菜单将只有默认机型"));
        return;
    }

#if WITH_EDITOR
    // 编辑器下确保扫描目录已入注册表（启动早期可能还没异步扫到）。
    // 打包版绝不能调用（尤其带 ForceRescan）：打包资产在 pak 里、磁盘上不存在，
    // 会把该路径的注册表条目按"磁盘已删除"清空，导致查不到任何机型
    Registry->ScanPathsSynchronous({ ScanPath }, true);
#endif

    // 按目录扫描全部资产（打包版注册表不保证有类派生数据，不做类过滤），
    // 循环里按"蓝图/生成的类"特征预筛后加载验证
    FARFilter Filter;
    Filter.PackagePaths.Add(FName(*ScanPath));
    Filter.bRecursivePaths = true;

    TArray<FAssetData> Assets;
    Registry->GetAssets(Filter, Assets);
    UE_LOG(LogTemp, Log, TEXT("DroneSwitcher: 扫描 %s 下资产 %d 个"), *ScanPath, Assets.Num());

    TArray<FString> TempNames;
    TArray<TSoftClassPtr<AFlyingPawn>> TempClasses;
    TSet<FName> SeenPackages;
    for (const FAssetData& Asset : Assets)
    {
        // 预筛：只要蓝图资产（编辑器下类为 Blueprint；打包下资产即生成的类，
        // 对象路径以 "_C" 结尾）。材质/网格/纹理等直接跳过，避免无谓加载
        const FString ObjectPath = Asset.ToSoftObjectPath().ToString();
        const bool bIsBlueprintAsset =
            Asset.AssetClassPath == UBlueprint::StaticClass()->GetClassPathName();
        const bool bIsGeneratedClass = ObjectPath.EndsWith(TEXT("_C"));
        if (!bIsBlueprintAsset && !bIsGeneratedClass)
        {
            continue;
        }

        // 编辑器下同一蓝图可能同时命中多个查询，按包名去重
        if (SeenPackages.Contains(Asset.PackageName))
        {
            continue;
        }
        SeenPackages.Add(Asset.PackageName);

        // 补 "_C" 后缀（原理见头文件 DiscoveredClasses 注释）
        FString ClassPath = ObjectPath;
        if (!ClassPath.EndsWith(TEXT("_C")))
        {
            ClassPath += TEXT("_C");
        }

        // 同步加载验证：确为 AFlyingPawn 子类才收入菜单（花括号初始化避免 most vexing parse）
        TSoftClassPtr<AFlyingPawn> ClassRef{FSoftObjectPath(ClassPath)};
        UClass* LoadedClass = ClassRef.LoadSynchronous();
        if (!LoadedClass || !LoadedClass->IsChildOf(AFlyingPawn::StaticClass()))
        {
            continue;
        }

        TempClasses.Add(ClassRef);
        // 显示名取蓝图资产名（BP_X450 -> X450）。打包版资产名可能带 "_C" 后缀
        // （资产即生成的类），所以从包名推导更稳妥：/Game/UAV/BP_X450 -> X450
        FString PackageName = Asset.PackageName.ToString();
        int32 SlashIdx = 0;
        PackageName.FindLastChar('/', SlashIdx);
        FString Name = PackageName.Mid(SlashIdx + 1);
        Name.RemoveFromStart(TEXT("BP_"));
        TempNames.Add(Name);
    }

    // 按显示名字母序排序（不区分大小写），菜单展示与索引对应关系保持一致
    TArray<int32> Order;
    for (int32 i = 0; i < TempNames.Num(); ++i)
    {
        Order.Add(i);
    }
    Order.Sort([&TempNames](int32 A, int32 B)
    {
        return FCString::Stricmp(*TempNames[A], *TempNames[B]) < 0;
    });
    for (int32 Idx : Order)
    {
        DiscoveredClasses.Add(TempClasses[Idx]);
        DisplayNames.Add(TempNames[Idx]);
        UE_LOG(LogTemp, Log, TEXT("DroneSwitcher: 发现机型 %s (%s)"),
            *TempNames[Idx], *TempClasses[Idx].ToSoftObjectPath().ToString());
    }
}

void ADroneModelSwitcher::GenerateThumbnails()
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
        &ADroneModelSwitcher::CapturePendingThumbnails, 0.2f, false);
}

void ADroneModelSwitcher::CapturePendingThumbnails()
{
    // 阶段 2：逐个拍照、销毁临时实例并更新菜单
    for (int32 i = 0; i < TempInstances.Num(); ++i)
    {
        UTextureRenderTarget2D* Thumb = nullptr;
        if (TempInstances[i])
        {
            Thumb = CaptureThumbnail(TempInstances[i]);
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
            CharThumb = CaptureThumbnail(CharTempInstances[i]);
            CharTempInstances[i]->Destroy();
        }
        if (MenuWidget)
        {
            MenuWidget->SetCharacterThumbnail(i, CharThumb);
        }
    }
    CharTempInstances.Reset();
}

UTextureRenderTarget2D* ADroneModelSwitcher::CaptureThumbnail(AActor* Source) const
{
    UTextureRenderTarget2D* RT = NewObject<UTextureRenderTarget2D>(GetTransientPackage());
    RT->ClearColor = FLinearColor(0.02f, 0.03f, 0.06f, 1.f);
    RT->InitAutoFormat(256, 256);
    RT->UpdateResourceImmediate(true);

    USceneCaptureComponent2D* Capture = NewObject<USceneCaptureComponent2D>(Source);
    Capture->TextureTarget = RT;
    // 根据包围盒自适应取景距离（系数越小模型在预览图中越大），约 3/4 俯视角度
    const FBox Bounds = Source->GetComponentsBoundingBox();
    const float Radius = FMath::Max3(Bounds.GetExtent().X, Bounds.GetExtent().Y, Bounds.GetExtent().Z);
    const float Dist = FMath::Clamp(Radius * 2.2f, 60.f, 400.f);
    const FVector Center = Bounds.GetCenter();
    const FVector Offset = FVector(-0.7f, -0.6f, 0.45f).GetSafeNormal() * Dist;
    Capture->SetWorldLocationAndRotation(Center + Offset, (-Offset).Rotation());
    Capture->FOVAngle = 60.f;
    Capture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
    Capture->bCaptureEveryFrame = false;
    Capture->bCaptureOnMovement = false;
    Capture->bAlwaysPersistRenderingState = true;
    // 只渲染该机型实例，背景为 ClearColor，得到干净的预览图
    Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
    Capture->ShowOnlyActors.Add(Source);
    Capture->RegisterComponent();
    Capture->CaptureScene();

    return RT;
}

void ADroneModelSwitcher::CreateWidgetInternal()
{
    if (!MenuWidget)
    {
        MenuWidget = CreateWidget<UDroneSwitchWidget>(GetWorld(), UDroneSwitchWidget::StaticClass());
    }
    if (!MenuWidget)
    {
        UE_LOG(LogTemp, Warning, TEXT("DroneSwitcher: 机型选择菜单创建失败"));
        return;
    }

    MenuWidget->BuildMenu(DisplayNames, CharacterNames);
    MenuWidget->OnModelPicked.AddDynamic(this, &ADroneModelSwitcher::ApplyModel);
    MenuWidget->OnSettingsRequested.AddDynamic(this, &ADroneModelSwitcher::OpenSettingsPanel);
    MenuWidget->OnMenuToggled.AddDynamic(this, &ADroneModelSwitcher::OnMenuToggled);
    // 页签点击只切换菜单显示（Widget 内部处理），不直接切操控对象；
    // 实际切换只发生在点击具体条目时（与机型一致的交互）
    MenuWidget->OnCharacterPicked.AddDynamic(this, &ADroneModelSwitcher::OnCharacterPicked);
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

void ADroneModelSwitcher::BindTabKey()
{
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    if (PC && PC->InputComponent)
    {
        PC->InputComponent->BindKey(EKeys::Tab, IE_Pressed, this, &ADroneModelSwitcher::ToggleMenu);
        // ESC：收起展开中的机型菜单（settings.json 配置面板随 OnMenuToggled 联动收起）
        PC->InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &ADroneModelSwitcher::CloseMenu);
    }
    else
    {
        // PlayerController 尚未就绪时稍后重试
        GetWorldTimerManager().SetTimer(TabBindRetryTimer, this,
            &ADroneModelSwitcher::BindTabKey, 1.0f, false);
    }
}

void ADroneModelSwitcher::ToggleMenu()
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

bool ADroneModelSwitcher::IsMenuOpen() const
{
    return MenuWidget && MenuWidget->IsOpen();
}

void ADroneModelSwitcher::CloseMenu()
{
    if (IsMenuOpen() && MenuWidget)
    {
        MenuWidget->ToggleMenu();
    }
}

void ADroneModelSwitcher::SyncInitialSelection()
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
        UE_LOG(LogTemp, Warning, TEXT("DroneSwitcher: 等待 %d 次仍未找到 AFlyingPawn，初始选中态未同步"),
            MaxSyncAttempts);
        return;
    }
    GetWorldTimerManager().SetTimer(SyncSelectionTimer, this,
        &ADroneModelSwitcher::SyncInitialSelection, 0.5f, false);
}

AFlyingPawn* ADroneModelSwitcher::FindDronePawn() const
{
    for (TActorIterator<AFlyingPawn> It(GetWorld()); It; ++It)
    {
        return *It;
    }
    return nullptr;
}

void ADroneModelSwitcher::ResetSimulation()
{
    // SimMode 由 AirSim 的 SimHUD 在运行时动态生成。reset() 会把所有载具瞬移回
    // 初始起飞位姿（TeleportPhysics）并重置飞控与物理引擎，效果等同重新点击 Play
    for (TActorIterator<ASimModeBase> It(GetWorld()); It; ++It)
    {
        It->reset();
        return;
    }
    UE_LOG(LogTemp, Warning, TEXT("DroneSwitcher: 未找到 AirSim SimMode，跳过位置重置"));
}

int32 ADroneModelSwitcher::GetCurrentModelIndex() const
{
    // BEIMING：外观切换只换网格/材质、不换 Pawn 类，且机型蓝图派生自默认机型
    // 蓝图时 IsChildOf 会把一切 Pawn 都判成第 0 项（默认机型）→"重复选择当前
    // 机型"早退，永远切不回默认。故运行期一律以此处显式跟踪值为准
    return CurrentModelIndex;
}

int32 ADroneModelSwitcher::InferModelIndexFromClass() const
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

void ADroneModelSwitcher::OpenSettingsPanel(int32 ModelIndex)
{
    // 保持机型菜单展开，直接唤出居中的仿真配置面板，并尝试选中该机型对应的载具配置条目
    // （配置面板由 SimConfigManager 在 BeginPlay 创建，GameMode 同一批生成，必然已就绪）
    const FString PreferEntryName = DisplayNames.IsValidIndex(ModelIndex)
        ? DisplayNames[ModelIndex] : FString();
    for (TActorIterator<ASimConfigManager> It(GetWorld()); It; ++It)
    {
        It->OpenSettingsPanel(PreferEntryName);
        return;
    }
    UE_LOG(LogTemp, Warning, TEXT("DroneSwitcher: 未找到 SimConfigManager，无法打开仿真配置面板"));
}

void ADroneModelSwitcher::OnMenuToggled(bool bOpen)
{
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

void ADroneModelSwitcher::ApplyModel(int32 Index)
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
        UE_LOG(LogTemp, Warning, TEXT("DroneSwitcher: 场景中没有 AFlyingPawn，无法切换外观"));
        return;
    }
    UClass* ModelClass = DiscoveredClasses[Index].LoadSynchronous();
    if (!ModelClass)
    {
        UE_LOG(LogTemp, Warning, TEXT("DroneSwitcher: 机型类加载失败"));
        return;
    }
    ApplyAppearanceFromBlueprint(Pawn, ModelClass);
    // 显式跟踪当前机型（外观切换不换 Pawn 类，不能靠类推断，见 GetCurrentModelIndex）
    CurrentModelIndex = Index;
    const FString Name = DisplayNames.IsValidIndex(Index) ? DisplayNames[Index]
        : DiscoveredClasses[Index].ToSoftObjectPath().GetAssetName();
    // 换外观后按机型切换 settings 文件并整体重置（等效重新点击 Play）：
    // 存在 settings_<机型>.json 时传感器/PhysicsParams 等按新机型配置重建生效
    SwitchModelSettings(Name);
    if (MenuWidget)
    {
        MenuWidget->HighlightSelected(Index);
    }

    if (GEngine)
    {
        GEngine->AddOnScreenDebugMessage((uint64)GetUniqueID() + Index + 1, 3.f, FColor::Green,
            FString::Printf(TEXT("外观已切换为 %s"), *Name));
    }
    UE_LOG(LogTemp, Log, TEXT("DroneSwitcher: 外观已切换为 %s"), *Name);
}

void ADroneModelSwitcher::SwitchModelSettings(const FString& ModelName)
{
    ASimHUD* HUD = nullptr;
    for (TActorIterator<ASimHUD> It(GetWorld()); It; ++It)
    {
        HUD = *It;
        break;
    }
    if (!HUD)
    {
        UE_LOG(LogTemp, Warning, TEXT("DroneSwitcher: 未找到 AirSim SimHUD，仅重置仿真、不切换配置文件"));
        ResetSimulation();
        return;
    }

    // 每机型一个配置文件（与默认 settings.json 同目录）：
    //   Documents/AirSim/settings.json          —— 默认/共用配置
    //   Documents/AirSim/settings_<机型>.json   —— 机型专属配置（可选）
    FString SafeName = FPaths::MakeValidFileName(ModelName);
    const FString ModelFileName = FString::Printf(TEXT("settings_%s.json"), *SafeName);
    const FString ModelFilePath = FPaths::ConvertRelativePathToFull(
        FString(msr::airlib::Settings::getUserDirectoryFullPath(TCHAR_TO_UTF8(*ModelFileName)).c_str()));

    FString TargetFile = TEXT("settings.json");
    if (FPaths::FileExists(ModelFilePath))
    {
        TargetFile = ModelFileName;
    }
    else
    {
        UE_LOG(LogTemp, Log, TEXT("DroneSwitcher: 未找到 %s，机型 %s 沿用默认 settings.json"),
            *ModelFilePath, *ModelName);
    }

    // 生效文件没变（如重复选同一机型）时无需重建 SimMode，直接整体重置
    if (HUD->GetActiveSettingsFileName().Equals(TargetFile, ESearchCase::IgnoreCase))
    {
        ResetSimulation();
        return;
    }

    // 覆盖 HUD 的"生效文件名"并原地重建 SimMode（重读文件、重启 API server）；
    // BEIMING patch: 重建第二阶段（销毁旧 SimMode + 重建）现在延迟 0.5s（见
    // ASimHUD::RecreateSimMode，给 RPC server 辅助关停线程留 quiesce 时间），
    // 因此整体重置延迟到 1.0s，确保落在新 SimMode 创建之后
    UE_LOG(LogTemp, Log, TEXT("DroneSwitcher: 机型 %s 切换配置文件为 %s，重建 SimMode"), *ModelName, *TargetFile);
    HUD->SetSettingsFileAndRecreate(TargetFile);
    GetWorldTimerManager().SetTimer(ModelSettingsResetTimer,
        FTimerDelegate::CreateWeakLambda(this, [this]() { ResetSimulation(); }), 1.0f, false);
}

void ADroneModelSwitcher::ApplyAppearanceFromBlueprint(AFlyingPawn* Pawn, UClass* SourceClass)
{
    // 注意：蓝图 CDO 上不包含在蓝图编辑器里添加的组件（SCS 组件只在实例构造时创建），
    // 因此这里临时生成一个实例来读取装配状态，读完立刻销毁（同帧内，不会渲染出来）
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Params.ObjectFlags |= RF_Transient;
    AActor* Source = GetWorld()->SpawnActor<AActor>(SourceClass, FTransform::Identity, Params);
    if (!Source)
    {
        UE_LOG(LogTemp, Warning, TEXT("DroneSwitcher: 生成机型 %s 的临时实例失败"),
            *SourceClass->GetName());
        return;
    }

    // 1. 机身：把蓝图根组件的网格套到当前 Pawn 的根组件（碰撞跟随网格资产）
    if (UStaticMeshComponent* LiveRoot = Cast<UStaticMeshComponent>(Pawn->GetRootComponent()))
    {
        if (const UStaticMeshComponent* SourceRoot = Cast<UStaticMeshComponent>(Source->GetRootComponent()))
        {
            if (SourceRoot->GetStaticMesh())
            {
                LiveRoot->SetStaticMesh(SourceRoot->GetStaticMesh());
            }
            // 同步材质覆盖：蓝图里在组件 Elements 槽位指定的配色必须一并复制，
            // 否则 Pawn 上残留的旧材质会盖住新网格自带的配色
            LiveRoot->OverrideMaterials = SourceRoot->OverrideMaterials;
            LiveRoot->MarkRenderStateDirty();
        }
    }

    // 2. 旋翼槽位：按 Rotation0~3 逐个复制蓝图里对应桨叶的网格/位置/可见性
    for (int32 i = 0; i < 4; ++i)
    {
        const FName RotName = FName(*FString::Printf(TEXT("Rotation%d"), i));

        URotatingMovementComponent* LiveRot = nullptr;
        TArray<URotatingMovementComponent*> LiveRots;
        Pawn->GetComponents<URotatingMovementComponent>(LiveRots);
        for (URotatingMovementComponent* Comp : LiveRots)
        {
            if (Comp->GetFName() == RotName)
            {
                LiveRot = Comp;
                break;
            }
        }
        UStaticMeshComponent* LiveBlade = LiveRot ? Cast<UStaticMeshComponent>(LiveRot->UpdatedComponent) : nullptr;
        if (!LiveBlade)
        {
            continue;
        }

        URotatingMovementComponent* SourceRot = nullptr;
        TArray<URotatingMovementComponent*> SourceRots;
        Source->GetComponents<URotatingMovementComponent>(SourceRots);
        for (URotatingMovementComponent* Comp : SourceRots)
        {
            if (Comp->GetFName() == RotName)
            {
                SourceRot = Comp;
                break;
            }
        }
        UStaticMeshComponent* SourceBlade = SourceRot ? Cast<UStaticMeshComponent>(SourceRot->UpdatedComponent) : nullptr;

        if (SourceBlade && SourceBlade->GetStaticMesh())
        {
            LiveBlade->SetStaticMesh(SourceBlade->GetStaticMesh());
            LiveBlade->SetRelativeTransform(SourceBlade->GetRelativeTransform());
            LiveBlade->SetVisibility(SourceBlade->IsVisible(), true);
            // 同步桨叶的材质覆盖，避免沿用 AirSim 原配色
            LiveBlade->OverrideMaterials = SourceBlade->OverrideMaterials;
            LiveBlade->MarkRenderStateDirty();
        }
        else
        {
            // 蓝图里该槽位为空：清空并隐藏
            LiveBlade->SetStaticMesh(nullptr);
            LiveBlade->SetVisibility(false, true);
        }
    }

    Source->Destroy();
}

void ADroneModelSwitcher::DiscoverCharacters()
{
    CharacterClasses.Reset();
    CharacterNames.Reset();

    // 第 0 项固定为自研 C++ 人物（传统输入绑定，不依赖任何蓝图/输入资产）
    auto AddFixedCharacter = [this](const FString& InPath, const FString& DisplayName)
    {
        if (InPath.IsEmpty())
        {
            return;
        }
        FString ClassPath = InPath;
        if (!ClassPath.EndsWith(TEXT("_C")) && !ClassPath.StartsWith(TEXT("/Script/")))
        {
            ClassPath += TEXT("_C");
        }
        CharacterClasses.Add(TSoftClassPtr<APawn>(FSoftObjectPath(ClassPath)));
        CharacterNames.Add(DisplayName);
    };
    AddFixedCharacter(CharacterClassPath, CharacterDisplayName);

    // 其它纯 C++ 角色（如商城 SciFi Beast），按登记顺序排在默认人物之后
    for (int32 i = 0; i < ExtraCharacterClasses.Num(); ++i)
    {
        AddFixedCharacter(ExtraCharacterClasses[i],
            ExtraCharacterDisplayNames.IsValidIndex(i) ? ExtraCharacterDisplayNames[i] : TEXT("角色"));
    }

    // 扫描 CharacterScanPath（递归）下的 ACharacter 子类蓝图，新增角色零代码
    IAssetRegistry* Registry = nullptr;
    if (FModuleManager::Get().IsModuleLoaded("AssetRegistry"))
    {
        Registry = &FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
    }
    if (Registry && !CharacterScanPath.IsEmpty())
    {
#if WITH_EDITOR
        Registry->ScanPathsSynchronous({ CharacterScanPath }, true);
#endif
        FARFilter Filter;
        Filter.PackagePaths.Add(FName(*CharacterScanPath));
        Filter.bRecursivePaths = true;
        TArray<FAssetData> Assets;
        Registry->GetAssets(Filter, Assets);

        TSet<FName> SeenPackages;
        TArray<FString> TempNames;
        TArray<TSoftClassPtr<APawn>> TempClasses;
        for (const FAssetData& Asset : Assets)
        {
            const FString ObjectPath = Asset.ToSoftObjectPath().ToString();
            const bool bIsBlueprintAsset =
                Asset.AssetClassPath == UBlueprint::StaticClass()->GetClassPathName();
            const bool bIsGeneratedClass = ObjectPath.EndsWith(TEXT("_C"));
            if (!bIsBlueprintAsset && !bIsGeneratedClass)
            {
                continue;
            }
            if (SeenPackages.Contains(Asset.PackageName))
            {
                continue;
            }
            SeenPackages.Add(Asset.PackageName);

            FString ClassPath = ObjectPath;
            if (!ClassPath.EndsWith(TEXT("_C")))
            {
                ClassPath += TEXT("_C");
            }
            TSoftClassPtr<APawn> ClassRef{FSoftObjectPath(ClassPath)};
            UClass* LoadedClass = ClassRef.LoadSynchronous();
            if (!LoadedClass || !LoadedClass->IsChildOf(ACharacter::StaticClass()))
            {
                continue;
            }

            TempClasses.Add(ClassRef);
            FString PackageName = Asset.PackageName.ToString();
            int32 SlashIdx = 0;
            PackageName.FindLastChar('/', SlashIdx);
            FString Name = PackageName.Mid(SlashIdx + 1);
            Name.RemoveFromStart(TEXT("BP_"));
            TempNames.Add(Name);
        }

        for (int32 i = 0; i < TempNames.Num(); ++i)
        {
            CharacterClasses.Add(TempClasses[i]);
            CharacterNames.Add(TempNames[i]);
            UE_LOG(LogTemp, Log, TEXT("DroneSwitcher: 发现人物 %s (%s)"),
                *TempNames[i], *TempClasses[i].ToSoftObjectPath().ToString());
        }
    }

    SpawnedCharacters.SetNum(CharacterClasses.Num());
}

void ADroneModelSwitcher::PrewarmCharacters()
{
    // 预热人物资产并钉住，防首次切换卡顿：缩略图阶段虽然加载过全部人物类，
    // 但临时实例销毁后无人引用，GC 会把蓝图类及其网格/动画整链回收——首次
    // 切人物时游戏线程整链同步重载，卡顿可达数秒，足以令地面站全体 RPC
    // 同时超时断连（GCS 云台随之误复位，表现为云台画面突变）。
    PrewarmedClasses.Reset();
    PrewarmedMeshes.Reset();
    PrewarmedAnimClasses.Reset();
    PrewarmedAnims.Reset();
    PrewarmedBlendSpaces.Reset();
    for (const TSoftClassPtr<APawn>& ClassRef : CharacterClasses)
    {
        UClass* Loaded = ClassRef.LoadSynchronous();
        if (!Loaded)
        {
            continue;
        }
        PrewarmedClasses.Add(Loaded);
        // C++ 默认人物的外观走 TSoftObjectPtr/TSoftClassPtr 惰性加载，
        // 这里读 CDO 默认值一并加载钉住
        if (ABeimingCharacter* CDO = Cast<ABeimingCharacter>(Loaded->GetDefaultObject()))
        {
            if (USkeletalMesh* Mesh = CDO->MeshAsset.LoadSynchronous())
            {
                PrewarmedMeshes.Add(Mesh);
            }
            if (UClass* AnimClass = CDO->MeshAnimClass.LoadSynchronous())
            {
                PrewarmedAnimClasses.Add(AnimClass);
            }
        }
        // 无 AnimBP 的裸动画角色（SciFi Beast）：动画序列由 C++ 状态机播放，
        // 同样需要钉住，否则缩略图阶段的临时实例销毁后首切会卡顿
        if (ASciFiBeastCharacter* BeastCDO = Cast<ASciFiBeastCharacter>(Loaded->GetDefaultObject()))
        {
            BeastCDO->PinAnimationAssets(PrewarmedAnims);
            if (UBlendSpace* BlendSpace = BeastCDO->LocomotionAsset.LoadSynchronous())
            {
                PrewarmedBlendSpaces.Add(BlendSpace);
            }
        }
    }
}

APawn* ADroneModelSwitcher::EnsureCharacterPawn(int32 Index)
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
        UE_LOG(LogTemp, Warning, TEXT("DroneSwitcher: 人物 %s 类加载失败"),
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

void ADroneModelSwitcher::OnCharacterPicked(int32 Index)
{
    // 已在操控该人物时重复点击直接忽略
    if (ActiveCategory == EControlCategory::Character && Index == ActiveCharIndex)
    {
        return;
    }
    SwitchToCharacter(Index);
}

void ADroneModelSwitcher::SwitchToCharacter(int32 Index)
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
    UE_LOG(LogTemp, Log, TEXT("DroneSwitcher: 已切换到人物操控：%s"), *Name);
}

void ADroneModelSwitcher::SwitchToDrone()
{
    if (ActiveCategory == EControlCategory::Drone)
    {
        return;
    }
    AFlyingPawn* Drone = FindDronePawn();
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    if (!Drone || !PC)
    {
        UE_LOG(LogTemp, Warning, TEXT("DroneSwitcher: 未找到无人机 Pawn，无法切回无人机操控"));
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
    UE_LOG(LogTemp, Log, TEXT("DroneSwitcher: 已切换回无人机操控"));
}
