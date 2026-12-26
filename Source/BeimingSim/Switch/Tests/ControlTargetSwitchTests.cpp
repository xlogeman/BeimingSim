#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Switch/UI/ControlTargetSwitchWidget.h"
#include "Switch/UI/ControlTargetTooltipWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/VerticalBox.h"
#include "Components/Button.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/Texture2D.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FControlTargetMenuTest, "BeimingSim.Switch.Menu",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FControlTargetMenuTest::RunTest(const FString&)
{
    UWorld* World = nullptr;
    for (const FWorldContext& Context : GEngine->GetWorldContexts())
    {
        if (Context.WorldType == EWorldType::Editor)
        {
            World = Context.World();
            break;
        }
    }
    if (!TestNotNull(TEXT("editor world"), World))
    {
        return false;
    }
    auto* Menu = CreateWidget<UControlTargetSwitchWidget>(World);
    Menu->BuildMenu();
    FControlTargetEntryData Entry;
    Entry.Name = TEXT("Test");
    Entry.Params.AddDefaulted_GetRef().Name = TEXT("Mass");
    Menu->SetEntries(EControlCategory::Drone, { Entry });
    Entry.Params.Reset();
    Entry.Thumbnail = NewObject<UTexture2D>(Menu);
    Menu->SetEntries(EControlCategory::Character, { Entry });
    TestTrue(TEXT("character preview reused"), Menu->GetThumbnail(EControlCategory::Character, 0) == Entry.Thumbnail.Get());
    Entry.Thumbnail = nullptr;
    Menu->SetEntries(EControlCategory::Vehicle, { Entry });
    Menu->SetEntries(EControlCategory::Map, { Entry, Entry });
    Menu->HighlightEntry(EControlCategory::Map, 0);
    auto GetList = [Menu](const TCHAR* Name)
    {
        return Cast<UVerticalBox>(Menu->GetWidgetFromName(FName(Name)));
    };
    auto* Drones = GetList(TEXT("DroneListBox"));
    auto* Characters = GetList(TEXT("CharListBox"));
    auto* Vehicles = GetList(TEXT("VehicleListBox"));
    auto* Maps = GetList(TEXT("MapListBox"));
    if (!Drones || !Characters || !Vehicles || !Maps)
    {
        AddError(TEXT("missing category list"));
        return false;
    }
    auto* Drone = CastChecked<UControlTargetEntryWidget>(Drones->GetChildAt(0));
    auto* Character = CastChecked<UControlTargetEntryWidget>(Characters->GetChildAt(0));
    auto* Car = CastChecked<UControlTargetEntryWidget>(Vehicles->GetChildAt(0));
    TestTrue(TEXT("drone actions"), Drone->OnEntrySettings.IsBound() && Drone->OnEntryPayload.IsBound());
    TestTrue(TEXT("character action"), Character->OnEntryBackpack.IsBound() && !Character->OnEntrySettings.IsBound());
    TestFalse(TEXT("vehicle has no backpack"), Car->OnEntryBackpack.IsBound());
    Menu->ToggleMenu();
    Drone->GetEntryButton()->OnHovered.Broadcast();
    UControlTargetTooltipWidget* Tip = nullptr;
    Menu->WidgetTree->ForEachWidget([&Tip](UWidget* Widget)
    {
        if (auto* Found = Cast<UControlTargetTooltipWidget>(Widget))
        {
            Tip = Found;
        }
    });
    if (!TestNotNull(TEXT("shared tooltip"), Tip))
    {
        return false;
    }
    auto* Params = CastChecked<UVerticalBox>(Tip->GetWidgetFromName(TEXT("TipParams")));
    TestEqual(TEXT("drone parameters displayed"), Params->GetChildrenCount(), 1);
    Menu->SetCategory(EControlCategory::Character);
    Character->GetEntryButton()->OnHovered.Broadcast();
    TestEqual(TEXT("no stale parameters"), Params->GetChildrenCount(), 0);
    Drone->GetEntryButton()->OnClicked.Broadcast();
    TestTrue(TEXT("hidden category ignored"), Menu->IsOpen());
    Menu->SetCategory(EControlCategory::Vehicle);
    Menu->SetEntries(EControlCategory::Vehicle, { Entry });
    TestEqual(TEXT("refresh replaces children"), Vehicles->GetChildrenCount(), 1);
    Car->OnEntryClicked.Broadcast(0);
    TestTrue(TEXT("detached row ignored"), Menu->IsOpen());
    Menu->SetCategory(EControlCategory::Map);
    CastChecked<UControlTargetEntryWidget>(Maps->GetChildAt(0))->OnEntryClicked.Broadcast(0);
    TestTrue(TEXT("current map ignored"), Menu->IsOpen());
    CastChecked<UControlTargetEntryWidget>(Maps->GetChildAt(1))->OnEntryClicked.Broadcast(1);
    TestFalse(TEXT("different map closes menu"), Menu->IsOpen());
    Menu->ToggleMenu();
    Menu->SetCategory(EControlCategory::Drone);
    Menu->HighlightEntry(EControlCategory::Drone, 0);
    Drone->GetEntryButton()->OnClicked.Broadcast();
    TestFalse(TEXT("same drone selectable"), Menu->IsOpen());
    return true;
}
#endif
