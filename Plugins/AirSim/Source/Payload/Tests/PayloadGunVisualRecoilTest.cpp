#include "Payload/Devices/Gun/PayloadGunVisualRecoil.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPayloadVisualRecoilTest, "Beiming.Payload.GunVisualRecoil",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPayloadVisualRecoilTest::RunTest(const FString&)
{
    auto* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!World)
        return false;
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    auto* Pawn = World->SpawnActor<APawn>();
    auto* Slot = NewObject<UStaticMeshComponent>(Pawn);
    Pawn->SetRootComponent(Slot);
    Slot->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
    Slot->RegisterComponent();
    const FTransform Base = Slot->GetComponentTransform();
    TestNull(TEXT("Disabled by default"), UPayloadGunVisualRecoil::Create(Slot, {}));
    auto* Visual = UPayloadGunVisualRecoil::Create(Slot, {1.f, 2.f, 0.f, 0.3f, 7.f});
    if (!TestNotNull(TEXT("Visual registered"), Visual))
        return false;
    TestTrue(TEXT("Original hidden"), Slot->bHiddenInGame);
    TestFalse(TEXT("Idle"), Visual->IsComponentTickEnabled());
    auto Step = [Visual](float Dt)
    {
        Visual->TickComponent(Dt, LEVELTICK_All, &Visual->PrimaryComponentTick);
    };
    Visual->Play();
    Step(0.036f);
    const auto Peak = Visual->GetRelativeTransform();
    TestTrue(TEXT("Kick"), Peak.GetLocation().X < -0.9);
    Visual->Play();
    Step(0.f);
    TestTrue(TEXT("Continuous retrigger"), Peak.Equals(Visual->GetRelativeTransform()));
    TestTrue(TEXT("Slot unchanged"), Slot->GetComponentTransform().Equals(Base));
    float Previous = Peak.Rotator().Pitch;
    for (int32 Index = 0; Index < 30; ++Index)
    {
        Step(0.036f);
        const float Pitch = Visual->GetRelativeRotation().Pitch;
        TestTrue(TEXT("Lift grows toward a bounded peak"), Pitch > Previous && Pitch <= 9.001f);
        Previous = Pitch;
        Step(0.064f);
        if (Index < 29)
            Visual->Play();
    }
    const double Raised = Visual->GetRelativeRotation().Pitch;
    Step(0.12f);
    TestTrue(TEXT("Lift eases away"), Visual->GetRelativeRotation().Pitch < Raised);
    Step(0.1f);
    TestTrue(TEXT("Exact reset"), Visual->GetRelativeTransform().Equals(FTransform::Identity));
    TestFalse(TEXT("No idle tick"), Visual->IsComponentTickEnabled());
    Visual->Play();
    Step(0.036f);
    TestTrue(TEXT("No residual lift"), Peak.Equals(Visual->GetRelativeTransform()));
    Visual->Remove();
    TestFalse(TEXT("Slot restored"), Slot->bHiddenInGame);
    return true;
}
#endif
