#include "Payload/PayloadRuntimeState.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPayloadLifecycleTest, "Beiming.Payload.Lifecycle",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPayloadLifecycleTest::RunTest(const FString&)
{
    using Runtime = UPayloadRuntimeState;
    auto* Left = NewObject<UStaticMeshComponent>();
    auto* Right = NewObject<UStaticMeshComponent>();
    auto* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (!TestNotNull(TEXT("Cube"), Mesh))
        return false;
    Left->SetStaticMesh(Mesh);
    Right->SetStaticMesh(Mesh);
    auto* A = Runtime::Resolve(Left);
    auto* B = Runtime::Resolve(Right);
    if (!A || !B)
        return false;
    TestTrue(TEXT("Independent IDs"), A->GetInstanceId() != B->GetInstanceId());
    A->SetState(EPayloadWorkState::Active);
    TestTrue(TEXT("Stable reads"), Runtime::Resolve(Left)->GetState() == EPayloadWorkState::Active);
    TestTrue(TEXT("Right unaffected"), B->GetState() == EPayloadWorkState::Idle);
    auto* Fresh = Runtime::Resolve(Left, true);
    A->SetState(EPayloadWorkState::Fault);
    TestTrue(TEXT("Replacement resets state"), Fresh != A && Fresh->GetState() == EPayloadWorkState::Idle);
    Left->SetStaticMesh(nullptr);
    TestNull(TEXT("Empty"), Runtime::Resolve(Left));
    TestNull(TEXT("Cleared"), Left->GetAssetUserDataOfClass(Runtime::StaticClass()));
    return true;
}
#endif
