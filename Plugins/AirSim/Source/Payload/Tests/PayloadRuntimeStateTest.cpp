#include "Payload/Runtime/PayloadRuntimeState.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Misc/AutomationTest.h"
#include "Payload/Registry/PayloadDeviceCatalog.h"
#include "Payload/Devices/Ak47/PayloadAk47Device.h"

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
    auto* A = Runtime::Initialize(Left);
    auto* B = Runtime::Initialize(Right);
    if (!A || !B)
        return false;
    TestTrue(TEXT("Independent IDs"), A->GetInstanceId() != B->GetInstanceId());
    A->SetState(EPayloadWorkState::Active);
    TestTrue(TEXT("Stable reads"), Runtime::FindBySlot(Left)->GetState() == EPayloadWorkState::Active);
    TestTrue(TEXT("Right unaffected"), B->GetState() == EPayloadWorkState::Idle);
    auto* Fresh = Runtime::Initialize(Left, true);
    A->SetState(EPayloadWorkState::Fault);
    TestTrue(TEXT("Replacement resets state"), Fresh != A && Fresh->GetState() == EPayloadWorkState::Idle);
    Runtime::Release(Left);
    Left->SetStaticMesh(nullptr);
    TestNull(TEXT("Empty"), Runtime::FindBySlot(Left));
    TestNull(TEXT("Cleared"), Left->GetAssetUserDataOfClass(Runtime::StaticClass()));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPayloadRegistryTest, "Beiming.Payload.Registry",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPayloadRegistryTest::RunTest(const FString&)
{
    using namespace AirSimPayload;
    const auto Catalog = GetDevices();
    TestFalse(TEXT("Catalog contains devices"), Catalog.IsEmpty());
    TSet<FString> Ids;
    for (const auto& Entry : Catalog)
    {
        TestTrue(TEXT("Unique mesh lookup"), FindByMeshName(Entry.mesh_name) == &Entry);
        const FString Id(Entry.device_id);
        TestTrue(TEXT("Unique nonempty device id"), !Id.IsEmpty() && !Ids.Contains(Id));
        Ids.Add(Id);
        TestTrue(TEXT("Positive mass"), DeviceMassKg(&Entry) > 0.f);
    }
    const auto* Ak47 = FindByMeshName(TEXT("Ak47_Mesh"));
    if (!TestNotNull(TEXT("AK-47 catalog entry"), Ak47))
        return false;
    TestEqual(TEXT("Gun category"), FString(Ak47->type), FString(TEXT("gun")));
    TestEqual(TEXT("AK-47 model"), FString(Ak47->device_id), FString(TEXT("ak47")));
    TestTrue(TEXT("AK-47 follows gimbal"), Ak47->follow_gimbal);
    auto* Device = CreateDevice(GetTransientPackage(), Ak47->mesh_name);
    TestTrue(TEXT("Gun base"), Device->IsA<UPayloadGunDevice>());
    TestTrue(TEXT("AK-47 factory"), Device->IsA<UPayloadAk47Device>());
    TestNull(TEXT("Unknown mesh"), FindByMeshName(TEXT("")));
    TestEqual(TEXT("Fallback mass"), DeviceMassKg(nullptr), 1.f);
    return true;
}
#endif
