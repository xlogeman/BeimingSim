#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "CameraPiPListWidget.generated.h"

class UCanvasPanel;
class UScrollBox;
class UVerticalBox;
class UCameraPiPEntryWidget;
struct FPiPCameraEntry;

/**
 * 画中画镜头选择面板（纯 C++ 构建 UMG）：屏幕右侧，
 * 按"无人机 / 人物 / 其他"分组列出扫描到的所有镜头，
 * 点击任一条目即弹出一个画中画小窗（可多开）。
 * 菜单每次展开时由 Manager 重新 BuildList，天然覆盖相机增减。
 */
UCLASS()
class BEIMINGSIM_API UCameraPiPListWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    /**
     * 构建面板内容（WidgetTree 一次性构建）。必须在 CreateWidget 之后、
     * AddToViewport 之前调用：Slate 在 AddToViewport 时从 WidgetTree 定型，
     * 构造函数阶段 WidgetTree 尚不可用，NativeConstruct 阶段则已来不及。
     */
    void BuildPanel();

    /** 点击镜头条目时广播（参数为 BuildList 时的条目下标） */
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPiPCameraPicked, int32, Index);
    FOnPiPCameraPicked OnCameraPicked;

    /** 按类别分组重建条目列表（每次展开菜单时调用） */
    void BuildList(const TArray<FPiPCameraEntry>& Entries);

    /** 展开/收起面板 */
    void ToggleMenu();

    /** 面板是否展开（ESC 关闭逻辑用） */
    bool IsOpen() const { return bOpen; }

protected:
    /** 收到某条目行转发的点击（行内先转成带 Index 的广播） */
    UFUNCTION()
    void HandleEntryClicked(int32 Index);

private:
    /** 添加一个类别分区（标题 + 条目按钮）；该类无条目时不添加 */
    void AddCategorySection(const FString& Title, const TArray<int32>& Indices,
        const TArray<FPiPCameraEntry>& Entries);

    UPROPERTY()
    TObjectPtr<UCanvasPanel> RootCanvas = nullptr;

    UPROPERTY()
    TObjectPtr<UScrollBox> ListScroll = nullptr;

    bool bOpen = false;
};
