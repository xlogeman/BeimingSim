#include "Payload/Core/PayloadDeviceBase.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Payload/PayloadRuntimeState.h"
#include "Payload/PayloadSlots.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPayloadCapabilityTest, "Beiming.Payload.Capabilities",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPayloadCapabilityTest::RunTest(const FString&)
{
    using Code = EPayloadErrorCode;
    using Runtime = UPayloadRuntimeState;
    auto* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!World)
        return false;
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    auto* Pawn = World->SpawnActor<APawn>();
    auto* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (!Pawn || !Mesh)
        return false;

    auto MakeSlot = [&](int32 Index)
    {
        auto* Slot = NewObject<UStaticMeshComponent>(Pawn, FName(AirSimPayload::kSlotNames[Index]));
        Pawn->AddInstanceComponent(Slot);
        Slot->SetStaticMesh(Mesh);
        return Slot;
    };
    auto* Left = MakeSlot(0);
    auto* Right = MakeSlot(1);
    auto* A = Runtime::Resolve(Left);
    auto* B = Runtime::Resolve(Right);
    auto* Device = A->GetDevice();
    auto* Other = B->GetDevice();
    if (!Device || !Other)
        return false;
    const auto Id = A->GetInstanceId();
    TestTrue(TEXT("Scoped lookup"), Runtime::Find(Pawn, Id) == A);
    FPayloadCapabilities Caps;
    TestTrue(TEXT("Empty default"), Device->GetCapabilities(Caps).IsOk() &&
        Caps.Properties.IsEmpty() && Caps.Actions.IsEmpty());

    const FString Key = TEXT("sample");
    const FString ReadOnly = TEXT("observed");
    const FString Action = TEXT("record");
    FPayloadPropertyDefinition Def;
    Def.DefaultValue.Set<int32>(1);
    Def.Min = 0;
    Def.Max = 10;
    TestTrue(TEXT("Register"), Device->RegisterProperty(Key, Def));
    TestFalse(TEXT("Reject duplicate"), Device->RegisterProperty(Key, Def));
    FPayloadActionDefinition Spec;
    Spec.Parameters.Add(Key, Def);
    int32 Calls = 0;
    TestTrue(TEXT("Register handler"), Device->RegisterAction(Action, Spec,
        [&Calls](const FPayloadValues&) { ++Calls; return FPayloadResult{}; }));
    Def.bWritable = false;
    Device->RegisterProperty(ReadOnly, Def);
    TestTrue(TEXT("Discover registered capabilities"), Device->GetCapabilities(Caps).IsOk() &&
        Caps.Properties.Num() == 2 && Caps.Actions.Contains(Action));

    FPayloadValues Changes;
    Changes.Add(Key).Set<int32>(4);
    TestTrue(TEXT("Write"), Device->SetProperties(Changes).IsOk());
    TestTrue(TEXT("Dispatch"), Device->ExecuteAction(Action, Changes).IsOk());
    TestTrue(TEXT("Other cannot write"), Other->SetProperties(Changes).Code == Code::UnsupportedProperty);
    TestTrue(TEXT("Other cannot act"), Other->ExecuteAction(Action, Changes).Code == Code::UnsupportedAction);
    Changes[Key].Set<int32>(12);
    TestTrue(TEXT("Range"), Device->SetProperties(Changes).Code == Code::OutOfRange);
    TestTrue(TEXT("Action range"), Device->ExecuteAction(Action, Changes).Code == Code::OutOfRange);
    TestEqual(TEXT("Only valid action executed"), Calls, 1);
    Changes[Key].Set<bool>(true);
    TestTrue(TEXT("Type"), Device->SetProperties(Changes).Code == Code::InvalidParameter);
    Changes[Key].Set<int32>(8);
    Changes.Add(ReadOnly).Set<int32>(5);
    TestTrue(TEXT("Read only"), Device->SetProperties(Changes).Code == Code::ReadOnlyProperty);
    FPayloadValues Snapshot;
    TestTrue(TEXT("Atomic validation"), Device->GetProperties(Snapshot).IsOk() &&
        Snapshot.Contains(Key) && Snapshot[Key].Get<int32>() == 4);
    Runtime::Release(Left, true);
    TestNull(TEXT("Lookup cannot revive detached device"), Runtime::Find(Pawn, Id));
    TestTrue(TEXT("Stale handler"), Device->ExecuteAction(Action).Code == Code::StaleInstance);
    TestTrue(TEXT("Stale read"), Device->GetProperties(Snapshot).Code == Code::StaleInstance && Snapshot.IsEmpty());
    TestTrue(TEXT("Remount"), Runtime::Resolve(Left)->GetInstanceId() != Id);
    Pawn->OnEndPlay.Broadcast(Pawn, EEndPlayReason::Destroyed);
    TestNull(TEXT("Owner teardown"), B->GetDevice());
    return true;
}
#endif
