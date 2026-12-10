#include "Camera/PiP/PiPCameraDiscovery.h"
#include "Camera/PiP/PiPCameraTypes.h"

#include "Camera/CameraComponent.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "PIPCamera.h"

void FPiPCameraDiscovery::DiscoverCameras(UWorld* World, TArray<FPiPCameraEntry>& OutEntries)
{
    if (!World)
    {
        return;
    }
    DiscoverDroneCameras(World, OutEntries);
    DiscoverPawnCameras(World, OutEntries);
}

void FPiPCameraDiscovery::DiscoverDroneCameras(UWorld* World, TArray<FPiPCameraEntry>& OutEntries)
{
    // 无人机相机：AirSim 按(settings 相机键) 命名的 APIPCamera Actor
    //（稳定名 BEIMING_Cam_<载具>_<键>，见 PawnSimApi::createCamerasFromSettings）
    for (TActorIterator<APIPCamera> It(World); It; ++It)
    {
        APIPCamera* Camera = *It;
        if (!IsValid(Camera) || Camera->IsPendingKillPending())
        {
            continue;
        }

        FPiPCameraEntry Entry;
        Entry.Owner = Camera;
        Entry.FollowComponent = Camera->GetRootComponent();

        // 显示名取稳定名末段（相机键，如 front_center）；
        // 命名法不匹配（理论上不存在）时回退 Actor 名
        const FString CameraName = Camera->GetName();
        const FString Prefix = TEXT("BEIMING_Cam_");
        if (CameraName.StartsWith(Prefix))
        {
            const int32 Sep = CameraName.Find(TEXT("_"), ESearchCase::IgnoreCase,
                ESearchDir::FromEnd, Prefix.Len());
            Entry.DisplayName = Sep != INDEX_NONE
                ? CameraName.Mid(Sep + 1) : CameraName.Mid(Prefix.Len());
        }
        else
        {
            Entry.DisplayName = CameraName;
        }
        Entry.Category = TEXT("无人机");
        OutEntries.Add(MoveTemp(Entry));
    }
}

void FPiPCameraDiscovery::DiscoverPawnCameras(UWorld* World, TArray<FPiPCameraEntry>& OutEntries)
{
    APlayerController* PC = World->GetFirstPlayerController();
    const APawn* PossessedPawn = PC ? PC->GetPawn() : nullptr;

    // 人物与其他 Pawn：取第一个 UCameraComponent（每 Pawn 一条，取多条意义不大）。
    // 空闲中的无人机 Pawn 没有相机组件，被 APIPCamera 路线覆盖，天然跳过。
    for (TActorIterator<APawn> It(World); It; ++It)
    {
        APawn* Pawn = *It;
        if (!IsValid(Pawn) || Pawn->IsPendingKillPending())
        {
            continue;
        }

        TArray<UCameraComponent*> Cameras;
        Pawn->GetComponents<UCameraComponent>(Cameras);
        if (Cameras.IsEmpty())
        {
            continue;
        }

        FPiPCameraEntry Entry;
        Entry.Owner = Pawn;
        Entry.FollowComponent = Cameras[0];

        // 显示名用编辑器标签（可读性优先），打包版无标签时回退实例名；
        // 当前被操控的 Pawn 标注"（正在操控）"，条目仍保留——玩家切走后可随时回看
        FString PawnName = Pawn->GetActorNameOrLabel();
        if (Pawn == PossessedPawn)
        {
            PawnName += TEXT("（正在操控）");
        }
        Entry.DisplayName = PawnName + TEXT(" · 视角");
        Entry.Category = Pawn->IsA<ACharacter>() ? TEXT("人物") : TEXT("其他");
        OutEntries.Add(MoveTemp(Entry));
    }
}
