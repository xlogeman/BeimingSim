#include "Camera/PiP/CameraPiPManager.h"

#include "Camera/PiP/PiPCameraDiscovery.h"
#include "Camera/PiP/UI/CameraPiPListWidget.h"
#include "Camera/PiP/UI/CameraPiPWindowWidget.h"

#include "Components/InputComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/CollisionProfile.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"

ACameraPiPManager::ACameraPiPManager()
{
    PrimaryActorTick.bCanEverTick = false;
}

void ACameraPiPManager::BeginPlay()
{
    Super::BeginPlay();

    if (!ListWidget)
    {
        ListWidget = CreateWidget<UCameraPiPListWidget>(GetWorld(),
            UCameraPiPListWidget::StaticClass());
    }
    if (ListWidget)
    {
        // WidgetTree 须在 AddToViewport 之前构建（同 Tab 菜单 BuildMenu 模式）
        ListWidget->BuildPanel();
        ListWidget->OnCameraPicked.AddDynamic(this, &ACameraPiPManager::HandleCameraPicked);
        ListWidget->AddToViewport(90);
    }

    BindKeys();

    if (GEngine)
    {
        GEngine->AddOnScreenDebugMessage((uint64)GetUniqueID(), 10.f, FColor::Cyan,
            TEXT("按 V 打开镜头监视（画中画）"));
    }
}

void ACameraPiPManager::BindKeys()
{
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    if (PC && PC->InputComponent)
    {
        // V：开合镜头列表（窗口开关走列表条目与标题栏按钮，不占按键）
        PC->InputComponent->BindKey(EKeys::V, IE_Pressed, this, &ACameraPiPManager::ToggleCameraMenu);
        // ESC：收起展开中的镜头列表（已展开的画中画窗口不受影响）
        PC->InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &ACameraPiPManager::CloseCameraMenu);
        UE_LOG(LogTemp, Log, TEXT("[CameraPiP] V/ESC 键绑定成功（PC=%s，InputComponent 就绪）"), *PC->GetName());
    }
    else
    {
        UE_LOG(LogTemp, Log, TEXT("[CameraPiP] PlayerController 未就绪，1 秒后重试键绑定"));
        GetWorldTimerManager().SetTimer(BindKeyRetryTimer, this,
            &ACameraPiPManager::BindKeys, 1.0f, false);
    }
}

void ACameraPiPManager::ToggleCameraMenu()
{
    // 键确实收到时必打印：若按 V 无此行，说明绑定没建立（多半是旧 DLL 或按键被消费）
    UE_LOG(LogTemp, Log, TEXT("[CameraPiP] 收到 V 键，ListWidget=%s"),
        ListWidget ? TEXT("有效") : TEXT("为空"));
    if (!ListWidget)
    {
        return;
    }

    if (!ListWidget->IsOpen())
    {
        // 每次展开重新扫描：热换装后的相机增减、新增人物/车辆自动纳入
        CurrentEntries.Reset();
        FPiPCameraDiscovery::DiscoverCameras(GetWorld(), CurrentEntries);
        ListWidget->BuildList(CurrentEntries);
        UE_LOG(LogTemp, Log, TEXT("[CameraPiP] 扫描到 %d 个镜头"), CurrentEntries.Num());
        for (const FPiPCameraEntry& Entry : CurrentEntries)
        {
            UE_LOG(LogTemp, Log, TEXT("[CameraPiP]   [%s] %s（Owner=%s）"),
                *Entry.Category, *Entry.DisplayName,
                Entry.Owner.IsValid() ? *Entry.Owner->GetName() : TEXT("无效"));
        }
    }
    ListWidget->ToggleMenu();
}

void ACameraPiPManager::CloseCameraMenu()
{
    if (ListWidget && ListWidget->IsOpen())
    {
        ListWidget->ToggleMenu();
    }
}

void ACameraPiPManager::HandleCameraPicked(int32 Index)
{
    if (!CurrentEntries.IsValidIndex(Index))
    {
        return;
    }
    OpenWindow(CurrentEntries[Index]);
}

void ACameraPiPManager::OpenWindow(const FPiPCameraEntry& Entry)
{
    USceneComponent* FollowComp = Entry.FollowComponent.Get();
    AActor* CameraOwner = Entry.Owner.Get();
    if (!FollowComp || !CameraOwner || CameraOwner->IsPendingKillPending())
    {
        return;
    }

    // 同一镜头重复点击直接忽略（窗口已存在）
    for (const FOpenWindow& Win : OpenWindows)
    {
        if (Win.FollowComponent == Entry.FollowComponent)
        {
            return;
        }
    }

    // 独立 RT：LDR 供 UMG 直显，不生成 mip
    UTextureRenderTarget2D* RT = NewObject<UTextureRenderTarget2D>(this);
    RT->InitCustomFormat(RTWidth, RTHeight, PF_B8G8R8A8, false);
    RT->ClearColor = FLinearColor(0.02f, 0.03f, 0.06f, 1.f);

    // 捕捉组件挂接到镜头组件（identity 相对变换），位姿自动跟随；
    // 关闭每帧自动捕捉，由统一刷新定时器手动驱动，多窗口开销可控
    USceneCaptureComponent2D* Capture = NewObject<USceneCaptureComponent2D>(CameraOwner,
        *FString::Printf(TEXT("BEIMING_PiP_%s"), *Entry.DisplayName));
    Capture->AttachToComponent(FollowComp, FAttachmentTransformRules::KeepRelativeTransform);
    Capture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
    Capture->FOVAngle = 90.f;
    Capture->bCaptureEveryFrame = false;
    Capture->bCaptureOnMovement = false;
    Capture->bAlwaysPersistRenderingState = true;
    Capture->RegisterComponent();
    Capture->CaptureScene();

    UCameraPiPWindowWidget* Window = CreateWidget<UCameraPiPWindowWidget>(GetWorld(),
        UCameraPiPWindowWidget::StaticClass());
    if (!Window)
    {
        Capture->DestroyComponent();
        return;
    }

    // 级联排布：主画面左下角起，多开时 5 个一组错位平铺
    const int32 Count = OpenWindows.Num();
    const FVector2D Position(32.f + (Count % 5) * 36.f,
        880.f - (Count % 5) * 36.f);
    Window->SetupWindow(Entry, RT, Position);
    Window->OnWindowClosed.AddDynamic(this, &ACameraPiPManager::HandleWindowClosed);
    Window->AddToViewport(92);

    FOpenWindow& Slot = OpenWindows.AddDefaulted_GetRef();
    Slot.Widget = Window;
    Slot.Capture = Capture;
    Slot.RT = RT;
    Slot.FollowComponent = FollowComp;

    // 首个窗口打开时启动统一刷新（10Hz），全部关闭后自动停表
    if (OpenWindows.Num() == 1)
    {
        GetWorldTimerManager().SetTimer(RefreshTimer, this,
            &ACameraPiPManager::RefreshWindows, 0.1f, true);
    }
}

void ACameraPiPManager::HandleWindowClosed(UCameraPiPWindowWidget* Window)
{
    for (int32 i = 0; i < OpenWindows.Num(); ++i)
    {
        if (OpenWindows[i].Widget == Window)
        {
            CloseWindow(i);
            return;
        }
    }
}

void ACameraPiPManager::CloseWindow(int32 WindowIndex)
{
    FOpenWindow& Win = OpenWindows[WindowIndex];
    if (Win.Widget.IsValid())
    {
        Win.Widget->RemoveFromParent();
        Win.Widget = nullptr;
    }
    if (Win.Capture)
    {
        Win.Capture->DestroyComponent();
        Win.Capture = nullptr;
    }
    Win.RT = nullptr;
    Win.FollowComponent = nullptr;
    OpenWindows.RemoveAt(WindowIndex);

    // 全部关闭后停掉刷新定时器
    if (OpenWindows.IsEmpty())
    {
        GetWorldTimerManager().ClearTimer(RefreshTimer);
    }
}

void ACameraPiPManager::RefreshWindows()
{
    for (int32 i = OpenWindows.Num() - 1; i >= 0; --i)
    {
        FOpenWindow& Win = OpenWindows[i];
        // 镜头随热换装/销毁消失时自动关窗，避免定格画面误导观察
        if (!Win.FollowComponent.IsValid())
        {
            CloseWindow(i);
            continue;
        }
        Win.Capture->CaptureScene();
    }
}
