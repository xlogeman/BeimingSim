#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "World/Environment/UI/SimEnvironmentWidget.h"
#include "World/Environment/SimEnvironmentController.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanelSlot.h"
#include "Engine/Engine.h"
#include "Engine/World.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSimEnvironmentPanelTest, "BeimingSim.UI.EnvironmentPanel",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSimEnvironmentPanelTest::RunTest(const FString&)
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

    FSimEnvironmentController::FState State;
    TestFalse(TEXT("Editor cannot query simulation physics"), FSimEnvironmentController(World).ReadState(State));
    auto* Widget = CreateWidget<USimEnvironmentWidget>(World);
    if (!TestNotNull(TEXT("environment widget"), Widget))
    {
        return false;
    }
    Widget->BuildPanel();
    auto* Panel = Widget->WidgetTree->FindWidget(FName(TEXT("Panel")));
    auto* Slot = Panel ? Cast<UCanvasPanelSlot>(Panel->Slot) : nullptr;
    if (!TestNotNull(TEXT("sidebar slot"), Slot))
    {
        return false;
    }
    TestTrue(TEXT("Right anchored"), Slot->GetAnchors().Minimum.X == 1.f && Slot->GetAlignment().X == 1.f);
    TestTrue(TEXT("Initially offscreen"), !Widget->IsOpen() && Slot->GetPosition().X > 0.f);
    Widget->TogglePanel();
    TestTrue(TEXT("Opens without a config manager"), Widget->IsOpen());
    Widget->TogglePanel();
    TestTrue(TEXT("Closing releases pointer"), !Widget->IsOpen() &&
        Widget->GetVisibility() == ESlateVisibility::HitTestInvisible);
    return true;
}
#endif
