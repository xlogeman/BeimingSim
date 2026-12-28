#pragma once

#include "CoreMinimal.h"

enum class ESimPanel : uint8
{
    None = 0,
    Switcher = 1 << 0,
    Cameras = 1 << 1,
    Environment = 1 << 2,
    Payload = 1 << 3,
    Settings = 1 << 4
};
ENUM_CLASS_FLAGS(ESimPanel)

namespace SimPanelPolicy
{
    inline constexpr ESimPanel SidePanels = ESimPanel::Switcher | ESimPanel::Cameras
        | ESimPanel::Environment | ESimPanel::Payload;

    inline ESimPanel PanelsToClose(ESimPanel Panel, bool bOpen)
    {
        using P = ESimPanel;
        if (!bOpen)
        {
            return Panel == P::Switcher ? P::Settings : P::None;
        }
        if (!EnumHasAnyFlags(SidePanels, Panel))
        {
            return P::None;
        }
        // 设备设置是切换菜单的子面板，不参与侧栏互斥。
        return SidePanels & ~Panel;
    }

    struct FInteraction
    {
        bool bPanelInput;
        bool bShowToolbar;
    };

    inline FInteraction Resolve(bool bPanelOpen, bool bOverlayActive, bool bClosing)
    {
        return { bPanelOpen || (bOverlayActive && !bClosing), !bPanelOpen && !bOverlayActive };
    }
}
