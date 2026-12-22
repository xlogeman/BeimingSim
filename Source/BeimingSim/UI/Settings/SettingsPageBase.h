#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "SettingsPageBase.generated.h"

class UWidget;
class UVerticalBox;

/**
 * 设置面板各页签页面的公共基类：统一"构建 / 回显 / 应用 / 恢复默认"接口，
 * 并提供"左标签 + 右控件"设置行布局。子类只关心自己页面的控件与数据。
 * 页面控件指针在 BuildContent 里用 WidgetTree->ConstructWidget 构建，
 * LoadFromSettings 须在 Slate 构建（加入视口）前调用，保证下拉框回显生效。
 */
UCLASS(Abstract)
class BEIMINGSIM_API USettingsPageBase : public UUserWidget
{
    GENERATED_BODY()

public:
    /** 构建本页控件树（CreateWidget 之后、AddToViewport 之前调用） */
    void BuildPage();

    /** 从设置系统读取当前值刷新控件回显 */
    virtual void LoadFromSettings() {}

    /** 把当前控件值应用到设置系统并保存 */
    virtual void ApplySettings() {}

    /** 恢复引擎默认值（含本页自定义持久化状态）并回显 */
    virtual void ApplyDefaults() {}

protected:
    /** 构建本页根控件（纯 C++ UMG） */
    virtual UWidget* BuildContent() PURE_VIRTUAL(USettingsPageBase::BuildContent, return nullptr;);

    /** 设置行：左标签（130 宽）+ 右控件（300 宽 Fill 布局） */
    void AddOptionRow(UVerticalBox* Parent, const FString& Label, UWidget* Content);
};
