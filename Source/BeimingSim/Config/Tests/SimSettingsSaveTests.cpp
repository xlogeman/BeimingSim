#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "Config/Services/SimSettingsEditSession.h"
#include "Config/Services/SimSettingsSaveService.h"
#include "Config/Data/SimSettingsRepository.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSimSettingsBatchTest, "BeimingSim.Config.BatchSave",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSimSettingsBatchTest::RunTest(const FString&)
{
    const auto MakeDraft = []()
    {
        auto Root = MakeShared<FJsonObject>();
        auto Vehicles = MakeShared<FJsonObject>();
        Vehicles->SetObjectField(TEXT("Demo"), MakeShared<FJsonObject>());
        Root->SetObjectField(TEXT("Vehicles"), Vehicles);
        return Root;
    };
    FSimSettingsEditSession Session;
    Session.Begin(TEXT("A.json"));
    FSimSettingsEntry Entry;
    Entry.DisplayName = TEXT("Demo");
    Entry.Path = { TEXT("Vehicles"), TEXT("Demo") };
    FSimSettingParam Param;
    Param.Key = TEXT("X");
    Param.RawValue = TEXT("42");
    Param.Type = 1;
    Session.Stash(Entry, { Param });
    const FString Camera = Session.AddDevice(TEXT("Demo"), TEXT("front"), 100, {});
    FSimSettingsEntry Preview;
    Preview.DisplayName = Camera;
    Session.Stash(Preview, { Param });
    const FString Missing = Session.AddDevice(TEXT("Missing"), TEXT("side"), 100, {});
    FString Error;
    TestFalse(TEXT("late failure rejects batch"), FSimSettingsSaveService::Stage(MakeDraft(), Session, Error));
    TestEqual(TEXT("pending devices retained"), Session.Devices().Num(), 2);
    TestEqual(TEXT("pending edits retained"), Session.Edits().Num(), 2);
    Session.CancelDevice(Missing);
    auto Draft = MakeDraft();
    if (!TestTrue(TEXT("retry succeeds"), FSimSettingsSaveService::Stage(Draft, Session, Error)))
    {
        return false;
    }
    const auto Vehicle = FSimSettingsRepository::NavigateObject(Draft, Entry.Path);
    const auto Front = FSimSettingsRepository::NavigateObject(Vehicle, { TEXT("Cameras"), TEXT("front") });
    TestTrue(TEXT("existing entry updated"), Vehicle && Vehicle->GetNumberField(TEXT("X")) == 42);
    TestTrue(TEXT("pending camera edits applied"), Front && Front->GetNumberField(TEXT("X")) == 42);
    TestFalse(TEXT("duplicate rejected"), FSimSettingsSaveService::Stage(Draft, Session, Error));
    Session.CancelDevice(Camera);
    Param.RawValue = TEXT("123bad");
    Session.Stash(Entry, { Param });
    TestFalse(TEXT("invalid numeric text rejected"), FSimSettingsSaveService::Stage(MakeDraft(), Session, Error));
    Session.AddDevice(TEXT("Demo"), TEXT("distance"), 5, {});
    Session.Begin(TEXT("B.json"));
    TestFalse(TEXT("file switch clears both queues"), Session.HasChanges());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSimSettingsReplaceTest, "BeimingSim.Config.FileReplacement",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSimSettingsReplaceTest::RunTest(const FString&)
{
    const FString Path = FPaths::CreateTempFilename(*FPaths::ProjectSavedDir(), TEXT("ConfigTest"), TEXT(".json"));
    const FString Original = TEXT("{}");
    const FString Updated = TEXT(R"({"Name":"测试"})");
    if (!TestTrue(TEXT("create test fixture"), FFileHelper::SaveStringToFile(Original, *Path)))
    {
        return false;
    }
    FString Contents;
    TestFalse(TEXT("invalid JSON rejected"), FSimSettingsRepository::ReplaceSettingsFile(Path, TEXT("{")));
    TestTrue(TEXT("original intact"), FFileHelper::LoadFileToString(Contents, *Path) && Contents == Original);
#if PLATFORM_WINDOWS
    // 文件打开时禁止删除共享，模拟目标被其它进程独占导致替换失败。
    {
        TUniquePtr<FArchive> Locked(IFileManager::Get().CreateFileReader(*Path));
        TestTrue(TEXT("hold original open"), Locked.IsValid());
        TestFalse(TEXT("locked target rejects replacement"), FSimSettingsRepository::ReplaceSettingsFile(Path, Updated));
    }
    TestTrue(TEXT("failed move preserves original"), FFileHelper::LoadFileToString(Contents, *Path) && Contents == Original);
#endif
    TestTrue(TEXT("replace valid JSON"), FSimSettingsRepository::ReplaceSettingsFile(Path, Updated));
    TestTrue(TEXT("UTF8 roundtrip"), FFileHelper::LoadFileToString(Contents, *Path) && Contents == Updated);
    IFileManager::Get().Delete(*Path);
    return true;
}
#endif
