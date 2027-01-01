#include "Payload/Devices/Gun/PayloadGunDevice.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Payload/Runtime/PayloadRuntimeState.h"
#include "Payload/Protocol/PayloadProtocol.h"
#include "Serialization/JsonSerializer.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPayloadGunTest, "Beiming.Payload.Gun",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPayloadGunTest::RunTest(const FString&)
{
    using Code = EPayloadErrorCode;
    using Op = EPayloadOperation;
    using Runtime = UPayloadRuntimeState;
    auto* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!World)
        return false;
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    auto* Pawn = World->SpawnActor<APawn>();
    // 目录按网格体资产名匹配型号。同名瞬态网格体即可命中 AK-47 工厂；
    // 自动化可能重复执行，先找既有对象避免改名后缀。
    auto* Mesh = FindObject<UStaticMesh>(GetTransientPackage(), TEXT("Ak47_Mesh"));
    if (!Mesh)
        Mesh = NewObject<UStaticMesh>(GetTransientPackage(), TEXT("Ak47_Mesh"));
    if (!Pawn || !Mesh)
        return false;
    auto* Slot = NewObject<UStaticMeshComponent>(Pawn, TEXT("socket_left"));
    Pawn->AddInstanceComponent(Slot);
    Slot->SetStaticMesh(Mesh);

    auto* RuntimeState = Runtime::Initialize(Slot);
    auto* Device = RuntimeState ? Cast<UPayloadGunDevice>(RuntimeState->GetDevice()) : nullptr;
    if (!TestNotNull(TEXT("Gun device mounted"), Device))
        return false;

    const std::string WireId = TCHAR_TO_UTF8(*RuntimeState->GetInstanceId().ToString(EGuidFormats::Digits));
    auto Request = [&](Op Operation, const TCHAR* Expected, const std::string& Body = {}, const std::string& Name = {})
    {
        const auto Raw = BeimingPayloadProtocol::Dispatch(Pawn, WireId, Operation, Body, Name);
        TSharedPtr<FJsonObject> Response;
        if (!TestTrue(TEXT("Valid response JSON"), FJsonSerializer::Deserialize(
                TJsonReaderFactory<>::Create(UTF8_TO_TCHAR(Raw.c_str())), Response) && Response.IsValid()))
            return MakeShared<FJsonObject>();
        TestEqual(TEXT("Response code"), Response->GetStringField(TEXT("error_code")), FString(Expected));
        TestEqual(TEXT("Success flag"), Response->GetBoolField(TEXT("success")), FString(Expected) == TEXT("OK"));
        return Response->GetObjectField(TEXT("data")).ToSharedRef();
    };
    auto Ammo = [&]()
    {
        FPayloadValues Snapshot;
        return Device->GetProperties(Snapshot).IsOk() && Snapshot.Contains(TEXT("ammo"))
            ? Snapshot.FindChecked(TEXT("ammo")).Get<int32>() : -1;
    };

    // 能力声明：开火/停射/换弹动作 + 弹药遥测 + 发射模式属性。
    const auto Caps = Request(Op::Capabilities, TEXT("OK"));
    const auto& Actions = Caps->GetObjectField(TEXT("actions"));
    TestTrue(TEXT("Fire declared"), Actions->HasField(TEXT("fire")));
    TestTrue(TEXT("Reload declared"), Actions->HasField(TEXT("reload")));
    TestTrue(TEXT("Fire stop declared"), Actions->HasField(TEXT("fire_stop")));
    const auto AmmoSchema = Caps->GetObjectField(TEXT("properties"))->GetObjectField(TEXT("ammo"));
    if (TestNotNull(TEXT("Ammo declared"), AmmoSchema.Get()))
    {
        TestEqual(TEXT("Ammo type"), AmmoSchema->GetStringField(TEXT("type")), FString(TEXT("int32")));
        TestEqual(TEXT("Ammo capacity"), AmmoSchema->GetIntegerField(TEXT("max")), 30);
        TestFalse(TEXT("Ammo read only"), AmmoSchema->GetBoolField(TEXT("writable")));
    }
    const auto ModeSchema = Caps->GetObjectField(TEXT("properties"))->GetObjectField(TEXT("fire_mode"));
    if (TestNotNull(TEXT("Fire mode declared"), ModeSchema.Get()))
    {
        TestEqual(TEXT("Mode type"), ModeSchema->GetStringField(TEXT("type")), FString(TEXT("string")));
        TestEqual(TEXT("Mode default"), ModeSchema->GetStringField(TEXT("default")), FString(TEXT("single")));
        TestTrue(TEXT("Mode writable"), ModeSchema->GetBoolField(TEXT("writable")));
    }
    TestEqual(TEXT("Ammo starts full"), Ammo(), 30);
    auto Mode = [&]()
    {
        const auto Props = Request(Op::Properties, TEXT("OK"));
        return Props->GetStringField(TEXT("fire_mode"));
    };
    TestEqual(TEXT("Mode starts single"), Mode(), FString(TEXT("single")));

    // 非法模式被设备级校验拒绝，原值保留（含类型错误与白名单外取值）。
    Request(Op::Set, TEXT("INVALID_PARAMETER"), R"({"fire_mode":"auto"})");
    Request(Op::Set, TEXT("INVALID_PARAMETER"), R"({"fire_mode":3})");
    TestEqual(TEXT("Mode unchanged"), Mode(), FString(TEXT("single")));

    // 弹药不可写；动作参数必须为空对象；未知动作被拒。
    Request(Op::Set, TEXT("READ_ONLY_PROPERTY"), R"({"ammo":10})");
    Request(Op::Action, TEXT("INVALID_PARAMETER"), R"({"x":1})", "fire");
    Request(Op::Action, TEXT("UNSUPPORTED_ACTION"), "{}", "unknown");

    // 开火逐发递减，30 发打空后空仓开火返回 DEVICE_BUSY。
    for (int32 Round = 30; Round >= 1; --Round)
    {
        Request(Op::Action, TEXT("OK"), "{}", "fire");
        if (Ammo() != Round - 1)
        {
            AddError(FString::Printf(TEXT("Ammo after fire: expected %d, got %d"), Round - 1, Ammo()), 0);
            return false;
        }
    }
    Request(Op::Action, TEXT("DEVICE_BUSY"), "{}", "fire");
    TestEqual(TEXT("Dry fire keeps empty"), Ammo(), 0);

    // 换弹补满；满弹换弹为无害空操作，仍返回成功。
    Request(Op::Action, TEXT("OK"), "{}", "reload");
    TestEqual(TEXT("Reloaded"), Ammo(), 30);
    Request(Op::Action, TEXT("OK"), "{}", "reload");

    // burst：扳机首响 + 推时两发，共 3 发后自停；循环外推步无副作用。
    Request(Op::Set, TEXT("OK"), R"({"fire_mode":"burst"})");
    Request(Op::Action, TEXT("OK"), "{}", "fire");
    TestEqual(TEXT("Burst first shot"), Ammo(), 29);
    Device->StepFiring();
    Device->StepFiring();
    TestEqual(TEXT("Burst completes"), Ammo(), 27);
    Device->StepFiring();
    TestEqual(TEXT("Burst stays stopped"), Ammo(), 27);
    Request(Op::Action, TEXT("OK"), "{}", "fire_stop");   // 停射幂等

    // 连射中重复触发被拒（DEVICE_BUSY 而非空仓）。
    Request(Op::Action, TEXT("OK"), "{}", "fire");        // 新一轮点射
    Request(Op::Action, TEXT("DEVICE_BUSY"), "{}", "fire");
    Device->StepFiring();
    Device->StepFiring();
    TestEqual(TEXT("Second burst done"), Ammo(), 24);

    // 换弹静默停射：补满后循环不再继续。
    Request(Op::Action, TEXT("OK"), "{}", "fire");
    TestEqual(TEXT("Burst running"), Ammo(), 23);
    Request(Op::Action, TEXT("OK"), "{}", "reload");
    TestEqual(TEXT("Reload refills"), Ammo(), 30);
    Device->StepFiring();
    TestEqual(TEXT("Reload stops firing"), Ammo(), 30);

    // 切模式静默停射。
    Request(Op::Action, TEXT("OK"), "{}", "fire");
    TestEqual(TEXT("Burst running again"), Ammo(), 29);
    Request(Op::Set, TEXT("OK"), R"({"fire_mode":"hold"})");
    Device->StepFiring();
    TestEqual(TEXT("Mode switch stops firing"), Ammo(), 29);

    // hold：按下即首响，推时连发；停射后推步无副作用，fire_stop 幂等。
    Request(Op::Action, TEXT("OK"), "{}", "fire");
    Device->StepFiring();
    TestEqual(TEXT("Hold firing"), Ammo(), 27);
    Request(Op::Action, TEXT("OK"), "{}", "fire_stop");
    Device->StepFiring();
    TestEqual(TEXT("Hold stopped"), Ammo(), 27);
    Request(Op::Action, TEXT("OK"), "{}", "fire_stop");

    // burst 在空仓前打不完时自然截断，打空后空仓开火被拒。
    Request(Op::Set, TEXT("OK"), R"({"fire_mode":"single"})");
    for (int32 Round = 0; Round < 24; ++Round)
        Request(Op::Action, TEXT("OK"), "{}", "fire");
    TestEqual(TEXT("Nearly empty"), Ammo(), 3);
    Request(Op::Set, TEXT("OK"), R"({"fire_mode":"burst"})");
    Request(Op::Action, TEXT("OK"), "{}", "fire");        // 2
    Device->StepFiring();                                 // 1
    Device->StepFiring();                                 // 0 打空自停
    Device->StepFiring();                                 // 已停，无副作用
    TestEqual(TEXT("Burst drains dry"), Ammo(), 0);
    Request(Op::Action, TEXT("DEVICE_BUSY"), "{}", "fire");
    Request(Op::Action, TEXT("OK"), "{}", "reload");
    Request(Op::Set, TEXT("OK"), R"({"fire_mode":"single"})");

    // 分离只换宿主：旧实例不可寻址，设备与弹药状态保留。
    auto* Host = World->SpawnActor<AActor>();
    auto* Body = NewObject<UStaticMeshComponent>(Host);
    Host->AddInstanceComponent(Body);
    Body->SetStaticMesh(Mesh);
    if (!TestTrue(TEXT("Transfer live instance"), Runtime::TransferOnDetach(Slot, Body)))
        return false;
    Request(Op::Action, TEXT("STALE_INSTANCE"), "{}", "fire");
    Request(Op::Properties, TEXT("STALE_INSTANCE"));
    // 分离后公开查询已失效，直接核对设备保留的内部状态。
    TestEqual(TEXT("Ammo preserved across detach"), Device->CurrentAmmo(), 30);
    return true;
}
#endif
