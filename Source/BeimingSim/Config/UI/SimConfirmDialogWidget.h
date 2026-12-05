#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "SimConfirmDialogWidget.generated.h"

class UBorder;
class UCanvasPanel;
class UTextBlock;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnSimConfirmDialogResult);

/**
 * 通用删除确认弹窗（遮罩铺满宿主画布 + 居中小框，默认 Collapsed）。
 * 自持全部控件与显隐；宿主通过 Open/Close 控制，确认/取消经 OnConfirmed/OnCancelled
 * 广播回调（实际删除动作由宿主执行）。
 */
UCLASS()
class BEIMINGSIM_API USimConfirmDialogWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    /**
     * 构建弹窗并挂到宿主画布：子 Widget 自身铺满宿主画布（内含遮罩与居中小框，
     * ZOrder 盖过主面板）。宿主构建面板时调用一次
     */
    void BuildInto(UCanvasPanel* HostCanvas, int32 BaseZOrder);

    /** 弹出并显示确认文案 */
    void Open(const FText& Message);

    /** 收起（确认/取消后内部自动调用，宿主收起面板时联动调用） */
    void Close();

    /** 点击"确认"后广播（弹窗已先行收起） */
    UPROPERTY(BlueprintAssignable)
    FOnSimConfirmDialogResult OnConfirmed;

    /** 点击"取消"后广播 */
    UPROPERTY(BlueprintAssignable)
    FOnSimConfirmDialogResult OnCancelled;

private:
    UFUNCTION()
    void OnYesClicked();

    UFUNCTION()
    void OnNoClicked();

    UPROPERTY()
    TObjectPtr<UBorder> Overlay = nullptr;

    UPROPERTY()
    TObjectPtr<UBorder> Box = nullptr;

    UPROPERTY()
    TObjectPtr<UTextBlock> MessageLabel = nullptr;
};
