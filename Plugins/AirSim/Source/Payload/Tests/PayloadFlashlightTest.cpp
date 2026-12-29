#include "Payload/Runtime/PayloadRuntimeState.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPayloadFlashlightTest, "Beiming.Payload.Flashlight",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPayloadFlashlightTest::RunTest(const FString&)
{
    using Runtime = UPayloadRuntimeState;
    auto* Mesh = LoadObject<UStaticMesh>(nullptr,
        TEXT("/Game/Payload/Lighting/Flashlight/Flashlight_Mesh.Flashlight_Mesh"));
    if (!TestNotNull(TEXT("Flashlight mesh"), Mesh))
        return false;
    auto* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!World)
        return false;
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    auto MakeHost = [Mesh](AActor* Owner)
    {
        auto* Host = NewObject<UStaticMeshComponent>(Owner);
        Owner->SetRootComponent(Host);
        Host->SetStaticMesh(Mesh);
        Host->RegisterComponent();
        return Host;
    };
    auto* Slot = MakeHost(World->SpawnActor<APawn>());
    const FName Socket(TEXT("LightSocket"));
    if (!TestTrue(TEXT("Socket saved on mesh"), Slot->DoesSocketExist(Socket)))
        return false;
    auto* State = Runtime::Initialize(Slot);
    auto* Lamp = Slot->GetOwner()->FindComponentByClass<USpotLightComponent>();
    if (!State || !TestNotNull(TEXT("Mounted light"), Lamp))
        return false;
    TestTrue(TEXT("Active"), State->GetState() == EPayloadWorkState::Active);
    TestTrue(TEXT("Visible"), Lamp->IsRegistered() && Lamp->IsVisible());
    Slot->SetWorldRotation(FRotator(20, 35, 0));
    TestTrue(TEXT("Follows socket"), Lamp->GetComponentTransform().EqualsNoScale(Slot->GetSocketTransform(Socket)));
    auto* Body = MakeHost(World->SpawnActor<AActor>());
    if (!TestTrue(TEXT("Detach"), Runtime::TransferOnDetach(Slot, Body)))
        return false;
    TestFalse(TEXT("Old lamp destroyed"), IsValid(Lamp));
    auto* Detached = Body->GetOwner()->FindComponentByClass<USpotLightComponent>();
    if (!TestNotNull(TEXT("Detached light"), Detached))
        return false;
    TestTrue(TEXT("Rebound"), Detached->GetAttachParent() == Body && Detached->GetAttachSocketName() == Socket);
    Runtime::Release(Body);
    TestFalse(TEXT("Released"), IsValid(Detached));
    return true;
}
#endif
