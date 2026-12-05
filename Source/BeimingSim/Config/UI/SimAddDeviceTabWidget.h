#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Config/Types/SimSettingsTypes.h"
#include "SimAddDeviceTabWidget.generated.h"

class UComboBoxString;
class UEditableTextBox;
class USimSettingsParamRowWidget;
class UVerticalBox;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnSimAddDeviceRequested);

/**
 * settings.json 配置面板的"添加设备"选项卡（选项卡 1）：设备名输入 + 类型下拉 +
 * 按类型默认模板生成的全部参数行（可改值）+ 添加按钮。
 * 自持表单与参数行控件；"添加"只通过 OnAddRequested 广播请求，校验、暂存、
 * 落盘与热生效全部由宿主面板（USimSettingsWidget）完成。
 */
UCLASS()
class BEIMINGSIM_API USimAddDeviceTabWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    /** 构建选项卡内容并挂到宿主面板的内容容器（面板构建时调用一次） */
    void BuildContent(UVerticalBox* Parent);

    /** 表单输入的新设备名（已去除首尾空白；可为空） */
    FString GetDeviceName() const;

    /** 下拉框当前设备编号（选项文本以编号开头；100+ImageType 为相机） */
    int32 GetDeviceCode() const;

    /** 收集参数行当前值：以类型默认模板为底、行值覆盖 RawValue（与模板一一对应） */
    void GetEditedParams(TArray<FSimSettingParam>& OutParams) const;

    /** 暂存成功后清空表单：设备名清空、参数行恢复类型默认 */
    void ResetForm();

    /** 点击"添加设备"按钮时广播（宿主面板绑定后执行校验与暂存） */
    UPROPERTY(BlueprintAssignable)
    FOnSimAddDeviceRequested OnAddRequested;

private:
    /** 按当前选中的设备类型重建默认参数行（类型模板全部参数，用户可改值） */
    void RebuildParamRows();

    UFUNCTION()
    void OnTypeChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

    UFUNCTION()
    void OnAddClicked();

    UPROPERTY()
    TObjectPtr<UEditableTextBox> NameBox = nullptr;

    UPROPERTY()
    TObjectPtr<UComboBoxString> TypeCombo = nullptr;

    UPROPERTY()
    TObjectPtr<UVerticalBox> ParamRowsBox = nullptr;

    /** 参数行（与 DefaultParams 一一对应，值由各行自己持有） */
    UPROPERTY()
    TArray<TObjectPtr<USimSettingsParamRowWidget>> ParamRows;

    /** 当前设备类型的全部默认参数（与 ParamRows 一一对应） */
    TArray<FSimSettingParam> DefaultParams;
};
