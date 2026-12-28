#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "UI/Management/SimPanelPolicy.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSimPanelPolicyTest, "BeimingSim.UI.PanelPolicy",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSimPanelPolicyTest::RunTest(const FString&)
{
    using P = ESimPanel;
    using namespace SimPanelPolicy;
    const P Panels[] = { P::Switcher, P::Cameras, P::Environment, P::Payload };
    for (P Opened : Panels)
    {
        for (P Other : Panels)
        {
            TestEqual(FString::Printf(TEXT("Opening %d closes %d only when different"),
                int32(Opened), int32(Other)), EnumHasAnyFlags(PanelsToClose(Opened, true), Other), Opened != Other);
        }
        TestTrue(TEXT("Closing a sidebar only closes its children"),
            PanelsToClose(Opened, false) == (Opened == P::Switcher ? P::Settings : P::None));
    }
    TestTrue(TEXT("Settings keeps its parent open"), PanelsToClose(P::Settings, true) == P::None);

    const auto Idle = Resolve(false, false, false);
    const auto Panel = Resolve(true, false, false);
    const auto Menu = Resolve(false, true, false);
    const auto Fade = Resolve(false, true, true);
    TestTrue(TEXT("Idle"), !Idle.bPanelInput && Idle.bShowToolbar);
    TestTrue(TEXT("Active sidebar retains input"), Panel.bPanelInput && !Panel.bShowToolbar);
    TestTrue(TEXT("Main menu"), Menu.bPanelInput && !Menu.bShowToolbar);
    TestTrue(TEXT("Fade restores controls before toolbar"), !Fade.bPanelInput && !Fade.bShowToolbar);
    return true;
}
#endif
