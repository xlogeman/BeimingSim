#include "Payload/Runtime/PayloadGimbalFollow.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Payload/Runtime/PayloadRuntimeState.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPayloadFollowTest, "Beiming.Payload.GimbalFollow",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPayloadFollowTest::RunTest(const FString&)
{
    auto* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!World) return false;
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    auto* Pawn = World->SpawnActor<APawn>();
    auto* Source = World->SpawnActor<AActor>();
    auto* Root = NewObject<USceneComponent>(Source);
    Source->SetRootComponent(Root);
    Root->RegisterComponent();
    auto* Base = NewObject<USceneComponent>(Pawn);
    Pawn->SetRootComponent(Base);
    Base->RegisterComponent();
    Pawn->SetActorRotation(FRotator(15, 40, 22));
    auto* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Payload/Lighting/Flashlight/Flashlight_Mesh.Flashlight_Mesh"));
    if (!TestNotNull(TEXT("Flashlight"), Mesh)) return false;
    auto* Slot = NewObject<UStaticMeshComponent>(Pawn);
    Slot->SetupAttachment(Base);
    Slot->SetStaticMesh(Mesh);
    Slot->RegisterComponent();
    const FRotator Original(12, 25, 0);
    Slot->SetRelativeLocationAndRotation(FVector(10, 20, -30), Original);
    const FVector Position = Slot->GetComponentLocation();
    auto* Follow = UPayloadGimbalFollow::ForVehicle(Pawn);
    Source->SetActorRotation(FRotator(-45, 65, 0));
    Follow->SetCamera(Source);
    UPayloadRuntimeState::Initialize(Slot);
    TestTrue(TEXT("Follow on mount"), Slot->GetComponentQuat().Equals(Source->GetActorQuat()));
    TestTrue(TEXT("Position unchanged"), Position.Equals(Slot->GetComponentLocation()));
    UPayloadRuntimeState::Release(Slot);
    TestTrue(TEXT("Restore on release"), Original.Equals(Slot->GetRelativeRotation()));
    UPayloadRuntimeState::Initialize(Slot);
    auto* Body = NewObject<UStaticMeshComponent>(World->SpawnActor<AActor>());
    Body->SetStaticMesh(Mesh);
    Body->SetWorldTransform(Slot->GetComponentTransform());
    const FQuat Before = Body->GetComponentQuat();
    TestTrue(TEXT("Detach"), UPayloadRuntimeState::TransferOnDetach(Slot, Body));
    Source->SetActorRotation(FRotator(-90, 0, 0));
    Follow->SetCamera(Source);
    TestTrue(TEXT("Detached body independent"), Before.Equals(Body->GetComponentQuat()));
    TestTrue(TEXT("Slot restored"), Original.Equals(Slot->GetRelativeRotation()));
    TestFalse(TEXT("No idle tick"), Follow->IsComponentTickEnabled());
    return true;
}
#endif
