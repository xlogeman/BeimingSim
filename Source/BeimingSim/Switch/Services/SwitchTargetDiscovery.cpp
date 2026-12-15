#include "Switch/Services/SwitchTargetDiscovery.h"

#include "Engine/Blueprint.h"
#include "Engine/World.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Modules/ModuleManager.h"
#include "GameFramework/Character.h"

#include "Vehicles/Multirotor/FlyingPawn.h"

void FSwitchTargetDiscovery::DiscoverModels(const FString& ScanPath,
    const FString& DefaultPawnBlueprintPath, const FString& DefaultModelName,
    TArray<TSoftClassPtr<AFlyingPawn>>& OutClasses, TArray<FString>& OutNames)
{
    OutClasses.Reset();
    OutNames.Reset();

    // 第 0 项固定为 AirSim 自带的默认机型（支持"切回默认"）。
    // 存的是蓝图生成的类（*_C）：UBlueprint 是编辑器专用类型，打包版无法加载，
    // 资产路径追加 "_C" 后即指向其 BlueprintGeneratedClass（编辑器/打包版均可加载）
    {
        FString ClassPath = DefaultPawnBlueprintPath;
        if (!ClassPath.EndsWith(TEXT("_C")))
        {
            ClassPath += TEXT("_C");
        }
        OutClasses.Add(TSoftClassPtr<AFlyingPawn>(FSoftObjectPath(ClassPath)));
        OutNames.Add(DefaultModelName);
    }

    IAssetRegistry* Registry = nullptr;
    if (FModuleManager::Get().IsModuleLoaded("AssetRegistry"))
    {
        Registry = &FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
    }
    if (!Registry)
    {
        UE_LOG(LogTemp, Warning, TEXT("ControlSwitcher: AssetRegistry 不可用，菜单将只有默认机型"));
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
    UE_LOG(LogTemp, Log, TEXT("ControlSwitcher: 扫描 %s 下资产 %d 个"), *ScanPath, Assets.Num());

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

        // 补 "_C" 后缀（原理见 DiscoveredClasses 注释）
        FString ClassPath = ObjectPath;
        if (!ClassPath.EndsWith(TEXT("_C")))
        {
            ClassPath += TEXT("_C");
        }

        // 同步加载验证：确为 AFlyingPawn 子类才收入菜单（花括号初始化避免 most vexing parse）
        TSoftClassPtr<AFlyingPawn> ClassRef{ FSoftObjectPath(ClassPath) };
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
        OutClasses.Add(TempClasses[Idx]);
        OutNames.Add(TempNames[Idx]);
        UE_LOG(LogTemp, Log, TEXT("ControlSwitcher: 发现机型 %s (%s)"),
            *TempNames[Idx], *TempClasses[Idx].ToSoftObjectPath().ToString());
    }
}

void FSwitchTargetDiscovery::DiscoverCharacters(const FString& ScanPath,
    const FString& DefaultClassPath, const FString& DefaultDisplayName,
    const TArray<FString>& ExtraClassPaths, const TArray<FString>& ExtraDisplayNames,
    TArray<TSoftClassPtr<APawn>>& OutClasses, TArray<FString>& OutNames)
{
    OutClasses.Reset();
    OutNames.Reset();

    // 第 0 项固定为自研 C++ 人物（传统输入绑定，不依赖任何蓝图/输入资产）
    auto AddFixedCharacter = [&OutClasses, &OutNames](const FString& InPath, const FString& DisplayName)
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
        OutClasses.Add(TSoftClassPtr<APawn>(FSoftObjectPath(ClassPath)));
        OutNames.Add(DisplayName);
    };
    AddFixedCharacter(DefaultClassPath, DefaultDisplayName);

    // 其它纯 C++ 角色（如商城 SciFi Beast），按登记顺序排在默认人物之后
    for (int32 i = 0; i < ExtraClassPaths.Num(); ++i)
    {
        AddFixedCharacter(ExtraClassPaths[i],
            ExtraDisplayNames.IsValidIndex(i) ? ExtraDisplayNames[i] : TEXT("角色"));
    }

    // 扫描 CharacterScanPath（递归）下的 ACharacter 子类蓝图，新增角色零代码
    IAssetRegistry* Registry = nullptr;
    if (FModuleManager::Get().IsModuleLoaded("AssetRegistry"))
    {
        Registry = &FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
    }
    if (Registry && !ScanPath.IsEmpty())
    {
#if WITH_EDITOR
        Registry->ScanPathsSynchronous({ ScanPath }, true);
#endif
        FARFilter Filter;
        Filter.PackagePaths.Add(FName(*ScanPath));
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
            TSoftClassPtr<APawn> ClassRef{ FSoftObjectPath(ClassPath) };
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
            OutClasses.Add(TempClasses[i]);
            OutNames.Add(TempNames[i]);
            UE_LOG(LogTemp, Log, TEXT("ControlSwitcher: 发现人物 %s (%s)"),
                *TempNames[i], *TempClasses[i].ToSoftObjectPath().ToString());
        }
    }
}

void FSwitchTargetDiscovery::DiscoverMaps(const FString& ScanPath, const FString& SublevelPrefix,
    TArray<FString>& OutPackageNames, TArray<FString>& OutDisplayNames)
{
    OutPackageNames.Reset();
    OutDisplayNames.Reset();

    if (ScanPath.IsEmpty())
    {
        return;
    }

    IAssetRegistry* Registry = nullptr;
    if (FModuleManager::Get().IsModuleLoaded("AssetRegistry"))
    {
        Registry = &FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
    }
    if (!Registry)
    {
        UE_LOG(LogTemp, Warning, TEXT("ControlSwitcher: AssetRegistry 不可用，地图菜单为空"));
        return;
    }

#if WITH_EDITOR
    // 与机型/人物扫描同一策略：编辑器下确保目录已入注册表；打包版绝不能强制重扫
    Registry->ScanPathsSynchronous({ ScanPath }, true);
#endif

    // 只关心关卡资产（.umap 的资产类即 UWorld），按目录递归扫描
    FARFilter Filter;
    Filter.PackagePaths.Add(FName(*ScanPath));
    Filter.bRecursivePaths = true;
    Filter.ClassPaths.Add(UWorld::StaticClass()->GetClassPathName());

    TArray<FAssetData> Assets;
    Registry->GetAssets(Filter, Assets);

    TArray<FString> TempNames;
    TArray<FString> TempPackages;
    for (const FAssetData& Asset : Assets)
    {
        // 子关卡约定：只收关卡名以 SublevelPrefix 开头的（如 L_S42_Vertical），
        // 主关卡（TestMap/Main 等常驻关卡）不进地图菜单
        FString PackageName = Asset.PackageName.ToString();
        int32 SlashIdx = 0;
        PackageName.FindLastChar('/', SlashIdx);
        const FString Name = PackageName.Mid(SlashIdx + 1);
        if (!SublevelPrefix.IsEmpty() && !Name.StartsWith(SublevelPrefix))
        {
            continue;
        }
        // 包名（如 /Game/Maps/L_S42_Vertical）供流送子关卡加载使用；显示名取包名末段
        TempPackages.Add(PackageName);
        TempNames.Add(Name);
    }

    // 按显示名字母序排序（不区分大小写），与机型/人物条目一致的菜单顺序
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
        OutPackageNames.Add(TempPackages[Idx]);
        OutDisplayNames.Add(TempNames[Idx]);
        UE_LOG(LogTemp, Log, TEXT("ControlSwitcher: 发现地图 %s (%s)"),
            *TempNames[Idx], *TempPackages[Idx]);
    }
}

int32 FSwitchTargetDiscovery::InferModelIndex(const AFlyingPawn* Pawn,
    const TArray<TSoftClassPtr<AFlyingPawn>>& DiscoveredClasses)
{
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
