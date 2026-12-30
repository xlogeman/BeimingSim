#include "Payload/Runtime/PayloadRuntimeState.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Payload/Registry/PayloadSlots.h"
#include "Payload/Protocol/PayloadProtocol.h"
#include "Serialization/JsonSerializer.h"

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
        auto* Host = NewObject<UStaticMeshComponent>(Owner, FName(AirSimPayload::kSlotNames[0]));
        Owner->SetRootComponent(Host);
        Host->SetStaticMesh(Mesh);
        Host->RegisterComponent();
        return Host;
    };
    auto* Pawn = World->SpawnActor<APawn>();
    auto* Slot = MakeHost(Pawn);
    const FName Socket(TEXT("LightSocket"));
    if (!TestTrue(TEXT("Socket saved on mesh"), Slot->DoesSocketExist(Socket)))
        return false;
    auto* State = Runtime::Initialize(Slot);
    auto* Lamp = Slot->GetOwner()->FindComponentByClass<USpotLightComponent>();
    if (!State || !TestNotNull(TEXT("Mounted light"), Lamp))
        return false;
    TestTrue(TEXT("Idle on mount"), State->GetState() == EPayloadWorkState::Idle);
    TestTrue(TEXT("Hidden on mount"), Lamp->IsRegistered() && !Lamp->IsVisible());
    Slot->SetWorldRotation(FRotator(20, 35, 0));
    TestTrue(TEXT("Follows socket"), Lamp->GetComponentTransform().EqualsNoScale(Slot->GetSocketTransform(Socket)));
    using Op = EPayloadOperation;
    const std::string Id = TCHAR_TO_UTF8(*State->GetInstanceId().ToString(EGuidFormats::Digits));
    auto Request = [&](Op Operation, const char* BodyJson, const TCHAR* Expected)
    {
        const auto Raw = BeimingPayloadProtocol::Dispatch(Pawn, Id, Operation, BodyJson);
        TSharedPtr<FJsonObject> Reply;
        if (!TestTrue(TEXT("Valid JSON"), FJsonSerializer::Deserialize(
                TJsonReaderFactory<>::Create(UTF8_TO_TCHAR(Raw.c_str())), Reply) && Reply.IsValid()))
            return MakeShared<FJsonObject>();
        TestEqual(TEXT("RPC code"), Reply->GetStringField(TEXT("error_code")), FString(Expected));
        return Reply->GetObjectField(TEXT("data")).ToSharedRef();
    };
    TestFalse(TEXT("Off by default"), Request(Op::Properties, "", TEXT("OK"))->GetBoolField(TEXT("enabled")));
    const auto Caps = Request(Op::Capabilities, "", TEXT("OK"));
    TestEqual(TEXT("Four properties"), Caps->GetObjectField(TEXT("properties"))->Values.Num(), 4);
    Request(Op::Set, R"({"enabled":false,"intensity":1200,"outer_cone_angle":24,"temperature":4200})", TEXT("OK"));
    TestTrue(TEXT("Switched off"), !Lamp->IsVisible() && State->GetState() == EPayloadWorkState::Idle);
    Request(Op::Set, R"({"enabled":true,"outer_cone_angle":90})", TEXT("OUT_OF_RANGE"));
    Request(Op::Set, R"({"enabled":1})", TEXT("INVALID_PARAMETER"));
    TestFalse(TEXT("Atomic rejection"), Request(Op::Properties, "", TEXT("OK"))->GetBoolField(TEXT("enabled")));
    Request(Op::Set, R"({"enabled":true})", TEXT("OK"));
    TestTrue(TEXT("Switched on"), Lamp->IsVisible() && State->GetState() == EPayloadWorkState::Active);
    auto CheckSettings = [this](USpotLightComponent* Component)
    {
        TestEqual(TEXT("Lumens"), Component->Intensity, 1200.f);
        TestEqual(TEXT("Outer angle"), Component->OuterConeAngle, 24.f);
        TestEqual(TEXT("Inner angle"), Component->InnerConeAngle, 12.f);
        TestEqual(TEXT("Kelvin"), Component->Temperature, 4200.f);
    };
    CheckSettings(Lamp);
    auto* Body = MakeHost(World->SpawnActor<AActor>());
    if (!TestTrue(TEXT("Detach"), Runtime::TransferOnDetach(Slot, Body)))
        return false;
    TestFalse(TEXT("Old lamp destroyed"), IsValid(Lamp));
    auto* Detached = Body->GetOwner()->FindComponentByClass<USpotLightComponent>();
    if (!TestNotNull(TEXT("Detached light"), Detached))
        return false;
    TestTrue(TEXT("Rebound"), Detached->GetAttachParent() == Body && Detached->GetAttachSocketName() == Socket);
    CheckSettings(Detached);
    Request(Op::Properties, "", TEXT("STALE_INSTANCE"));
    Runtime::Release(Body);
    TestFalse(TEXT("Released"), IsValid(Detached));
    return true;
}
#endif
