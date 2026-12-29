#include "Payload/Core/PayloadDeviceBase.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Beiming/BeimingPayload.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Payload/Runtime/PayloadRuntimeState.h"
#include "Payload/Registry/PayloadSlots.h"
#include "Payload/Protocol/PayloadProtocol.h"
#include "Serialization/JsonSerializer.h"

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
    TArray<FPayloadSlotSnapshot> Slots;
    std::string Json;
    FBeimingPayload::GetSlotSnapshots(Pawn, Slots);
    FBeimingPayload::BuildSlotStatusJson(Pawn, TEXT("PX4"), Json);
    TestNull(TEXT("Reading uninitialized mesh creates no device"), Runtime::FindBySlot(Left));
    FBeimingPayload::InitializeSlots(Pawn);
    const auto* A = Runtime::FindBySlot(Left);
    const auto* B = Runtime::FindBySlot(Right);
    if (!TestNotNull(TEXT("Initial left"), A) || !TestNotNull(TEXT("Initial right"), B))
        return false;
    FBeimingPayload::InitializeSlots(Pawn);
    FBeimingPayload::GetSlotSnapshots(Pawn, Slots);
    FBeimingPayload::BuildSlotStatusJson(Pawn, TEXT("PX4"), Json);
    TSharedPtr<FJsonObject> Status;
    if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(UTF8_TO_TCHAR(Json.c_str())), Status)
        || !Status || Slots.Num() != AirSimPayload::kSlotCount)
        return false;
    const auto& Rows = Status->GetArrayField(TEXT("slots"));
    if (!TestEqual(TEXT("Snapshot count"), Rows.Num(), Slots.Num()))
        return false;
    for (int32 Index = 0; Index < Slots.Num(); ++Index)
    {
        const auto& Row = Rows[Index]->AsObject();
        TestEqual(TEXT("Slot order"), Row->GetStringField(TEXT("name")), Slots[Index].SlotName);
        TestEqual(TEXT("Status state"), Row->GetStringField(TEXT("state")), Slots[Index].State);
        TestEqual(TEXT("Status ID"), Row->GetStringField(TEXT("instance_id")),
            Slots[Index].InstanceId.ToString(EGuidFormats::Digits));
    }
    TestTrue(TEXT("Stable installation"), Slots[0].InstanceId == A->GetInstanceId());
    auto* Device = A->GetDevice();
    auto* Other = B->GetDevice();
    if (!Device || !Other)
        return false;
    const auto Id = A->GetInstanceId();
    TestTrue(TEXT("Device context"), Device->IsMounted() && Device->GetSlotComponent() == Left &&
        Device->GetVehiclePawn() == Pawn && Device->GetInstanceId() == Id);
    TestTrue(TEXT("Device updates its own state"), Device->SetWorkState(EPayloadWorkState::Active) &&
        A->GetState() == EPayloadWorkState::Active && B->GetState() == EPayloadWorkState::Idle);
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
    using Op = EPayloadOperation;
    const std::string WireId = TCHAR_TO_UTF8(*Id.ToString(EGuidFormats::Digits));
    auto Request = [&](Op Operation, const TCHAR* Expected, const std::string& Body = {}, const std::string& Name = {})
    {
        const auto Raw = BeimingPayloadProtocol::Dispatch(Pawn, WireId, Operation, Body, Name);
        TSharedPtr<FJsonObject> Response;
        if (!TestTrue(TEXT("Valid response JSON"), FJsonSerializer::Deserialize(
                TJsonReaderFactory<>::Create(UTF8_TO_TCHAR(Raw.c_str())), Response) && Response.IsValid()))
            return MakeShared<FJsonObject>();
        TestEqual(TEXT("Response code"), Response->GetStringField(TEXT("error_code")), FString(Expected));
        TestEqual(TEXT("Success flag"), Response->GetBoolField(TEXT("success")), FString(Expected) == TEXT("OK"));
        TestEqual(TEXT("Version"), Response->GetIntegerField(TEXT("protocol_version")), 1);
        return Response->GetObjectField(TEXT("data")).ToSharedRef();
    };
    const auto Schema = Request(Op::Capabilities, TEXT("OK"));
    TestTrue(TEXT("Action schema"), Schema->GetObjectField(TEXT("actions"))->HasField(Action));
    TestTrue(TEXT("Property schema"), Schema->GetObjectField(TEXT("properties"))->HasField(Key));
    Request(Op::Set, TEXT("OK"), R"({"sample":7})");
    Device->SetPropertyValidator([Key, ReadOnly](const FPayloadValues& Proposed) -> FPayloadResult {
        if (Proposed.FindChecked(Key).Get<int32>() == 6 && Proposed.FindChecked(ReadOnly).Get<int32>() == 1)
            return { EPayloadErrorCode::DeviceBusy, Key };
        return {};
    });
    Request(Op::Set, TEXT("OK"), R"({"sample":5})");
    Request(Op::Set, TEXT("DEVICE_BUSY"), R"({"sample":6})");
    TestEqual(TEXT("Rejected write unchanged"), Request(Op::Properties, TEXT("OK"))->GetIntegerField(Key), 5);
    Request(Op::Set, TEXT("OK"), R"({"sample":7})");
    Request(Op::Set, TEXT("OK"), "{}");
    Request(Op::Set, TEXT("INVALID_PARAMETER"), R"({"sample":1.5})");
    Request(Op::Set, TEXT("INVALID_PARAMETER"), R"({"sample":"3"})");
    Request(Op::Set, TEXT("INVALID_PARAMETER"), "[]");
    Request(Op::Set, TEXT("READ_ONLY_PROPERTY"), R"({"sample":2,"observed":4})");
    Request(Op::Set, TEXT("OUT_OF_RANGE"), R"({"sample":11})");
    Request(Op::Set, TEXT("UNSUPPORTED_PROPERTY"), R"({"unknown":1})");
    TestEqual(TEXT("Wire readback"), Request(Op::Properties, TEXT("OK"))->GetIntegerField(Key), 7);
    Request(Op::Action, TEXT("UNSUPPORTED_ACTION"), "{}", "unknown");
    Request(Op::Action, TEXT("INVALID_PARAMETER"), "{}", "record");
    Request(Op::Action, TEXT("OK"), R"({"sample":2})", "record");
    TestEqual(TEXT("Wire action dispatched once"), Calls, 2);
    auto* Host = World->SpawnActor<AActor>();
    auto* Body = NewObject<UStaticMeshComponent>(Host);
    Host->AddInstanceComponent(Body);
    Body->SetStaticMesh(Mesh);
    if (!TestTrue(TEXT("Transfer live instance"), Runtime::TransferOnDetach(Left, Body)))
        return false;
    TestTrue(TEXT("Same device on independent host"), Device->IsDetached() &&
        Device->GetHostComponent() == Body && A->GetDevice() == Device &&
        Device->Values().FindChecked(Key).Get<int32>() == 7);
    Request(Op::Properties, TEXT("STALE_INSTANCE"));
    FBeimingPayload::BuildSlotStatusJson(Pawn, TEXT("PX4"), Json);
    FBeimingPayload::GetSlotSnapshots(Pawn, Slots);
    TestTrue(TEXT("Read cannot revive released instance"), !Slots[0].InstanceId.IsValid() &&
        !Runtime::FindBySlot(Left));
    TestNull(TEXT("Lookup cannot revive detached device"), Runtime::Find(Pawn, Id));
    TestTrue(TEXT("Stale handler"), Device->ExecuteAction(Action).Code == Code::StaleInstance);
    TestTrue(TEXT("Stale read"), Device->GetProperties(Snapshot).Code == Code::StaleInstance && Snapshot.IsEmpty());
    auto* Fresh = Runtime::Initialize(Left);
    if (!TestNotNull(TEXT("Remount"), Fresh))
        return false;
    TestTrue(TEXT("New instance"), Fresh->GetInstanceId() != Id);
    TestTrue(TEXT("Detached device loses aircraft access"), !Device->IsMounted() && !Device->GetSlotComponent() &&
        !Device->GetVehiclePawn() && !Device->GetInstanceId().IsValid());
    TestTrue(TEXT("Old device cannot affect replacement"), Device->SetWorkState(EPayloadWorkState::Fault) &&
        Fresh->GetState() == EPayloadWorkState::Idle);
    Pawn->OnEndPlay.Broadcast(Pawn, EEndPlayReason::Destroyed);
    TestNull(TEXT("Owner teardown"), B->GetDevice());
    TestTrue(TEXT("Independent lifetime"), A->GetDevice() == Device);
    Host->OnEndPlay.Broadcast(Host, EEndPlayReason::Destroyed);
    TestNull(TEXT("Final host teardown"), A->GetDevice());
    return true;
}
#endif
