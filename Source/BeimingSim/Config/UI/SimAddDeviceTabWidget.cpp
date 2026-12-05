#include "Config/UI/SimAddDeviceTabWidget.h"

#include "Config/Data/SimSettingsDeviceTemplates.h"
#include "Config/UI/SimSettingsParamRowWidget.h"
#include "UI/Common/SimPanelStyle.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

using namespace SimPanelStyle;

// 注：本文件不定义匿名命名空间辅助函数，避免 Unity Build 中与其它 cpp 同名冲突
//（ComboBox 样式/字体辅助已上移到 SimPanelStyle）。

void USimAddDeviceTabWidget::BuildContent(UVerticalBox* Parent)
{
    UVerticalBox* Root = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("AddDeviceTabBox"));
    WidgetTree->RootWidget = Root;
    AddSectionHeader(WidgetTree, Root, TEXT("添加设备（选类型 → 改参数 → 点添加）"));

    // 设备名 + 类型下拉行
    UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("NewDeviceRow"));
    NameBox = WidgetTree->ConstructWidget<UEditableTextBox>();
    NameBox->SetWidgetStyle(SimSettingsRowStyle::MakeTextBoxStyle());
    NameBox->SetHintText(FText::FromString(TEXT("新设备名")));
    USizeBox* NameSizeBox = WidgetTree->ConstructWidget<USizeBox>();
    NameSizeBox->SetWidthOverride(200.f);
    NameSizeBox->SetContent(NameBox);
    Row->AddChildToHorizontalBox(NameSizeBox)->SetVerticalAlignment(VAlign_Center);

    TypeCombo = WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(), TEXT("NewDeviceTypeCombo"));
    TypeCombo->SetWidgetStyle(MakeComboStyle());
    SetComboFont(TypeCombo, MakeRowFont());
    // 选项以编号开头：传感器 SensorType 取自 AirLib SensorBase.hpp（12 为自研 RaycastLidar，
    // 9-11 为模板/UWB/WiFi）；100+ImageType 为相机（AirSim ImageType 0-6）
    for (const TCHAR* Option : { TEXT("1 气压计"), TEXT("2 IMU"), TEXT("3 GPS"), TEXT("4 磁力计"),
        TEXT("5 距离传感器"), TEXT("6 Lidar"), TEXT("7 Echo"), TEXT("8 GPULidar"), TEXT("12 射线雷达（自研）"),
        TEXT("9 模板传感器"), TEXT("10 UWB 定位"), TEXT("11 WiFi 测距"),
        TEXT("100 RGB 相机"), TEXT("101 深度相机（平面）"), TEXT("102 深度相机（透视）"),
        TEXT("103 深度可视化相机"), TEXT("104 分割相机"), TEXT("105 红外相机"), TEXT("106 法线相机") })
    {
        TypeCombo->AddOption(Option);
    }
    if (TypeCombo->GetOptionCount() > 0)
    {
        TypeCombo->SetSelectedIndex(1); // 默认 IMU
    }
    TypeCombo->OnSelectionChanged.AddDynamic(this, &USimAddDeviceTabWidget::OnTypeChanged);
    Row->AddChildToHorizontalBox(TypeCombo)->SetVerticalAlignment(VAlign_Center);
    Root->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, 2));

    // 类型默认参数行（切换类型时重建，全部参数可改）
    UTextBlock* ParamHint = MakeLabel(WidgetTree, TEXT("该类型全部参数（改好后点添加按钮）："), 13, ParamLabelColor);
    Root->AddChildToVerticalBox(ParamHint)->SetPadding(FMargin(2, 6, 0, 0));

    ParamRowsBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("NewDeviceParamRowsBox"));
    Root->AddChildToVerticalBox(ParamRowsBox)->SetPadding(FMargin(0, 2));

    // 添加按钮（校验/暂存/落盘/热生效由宿主面板完成）
    UButton* AddDeviceBtn = MakeButton(WidgetTree, TEXT("添加设备"), true);
    AddDeviceBtn->OnClicked.AddDynamic(this, &USimAddDeviceTabWidget::OnAddClicked);
    UHorizontalBox* AddBtnRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("AddBtnRow"));
    UHorizontalBoxSlot* AddBtnSlot = AddBtnRow->AddChildToHorizontalBox(AddDeviceBtn);
    AddBtnSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    Root->AddChildToVerticalBox(AddBtnRow)->SetPadding(FMargin(0, 6, 0, 0));

    Parent->AddChildToVerticalBox(this);

    // 初始按默认类型（IMU）填充参数行
    RebuildParamRows();
}

FString USimAddDeviceTabWidget::GetDeviceName() const
{
    return NameBox ? NameBox->GetText().ToString().TrimStartAndEnd() : FString();
}

int32 USimAddDeviceTabWidget::GetDeviceCode() const
{
    return TypeCombo ? FCString::Atoi(*TypeCombo->GetSelectedOption()) : 0;
}

void USimAddDeviceTabWidget::GetEditedParams(TArray<FSimSettingParam>& OutParams) const
{
    OutParams = DefaultParams;
    for (int32 i = 0; i < OutParams.Num() && i < ParamRows.Num(); ++i)
    {
        OutParams[i].RawValue = ParamRows[i]->GetValue();
    }
}

void USimAddDeviceTabWidget::ResetForm()
{
    if (NameBox)
    {
        NameBox->SetText(FText::GetEmpty());
    }
    RebuildParamRows();
}

void USimAddDeviceTabWidget::RebuildParamRows()
{
    for (UWidget* Row : ParamRows)
    {
        WidgetTree->RemoveWidget(Row);
    }
    ParamRows.Reset();
    if (!ParamRowsBox || !TypeCombo)
    {
        return;
    }

    // 选项文本以编号开头，按设备编号取类型全部默认参数（100+ 为相机）
    const int32 DeviceCode = FCString::Atoi(*TypeCombo->GetSelectedOption());
    FSimSettingsDeviceTemplates::GetDeviceDefaultParams(DeviceCode, DefaultParams);
    for (const FSimSettingParam& Param : DefaultParams)
    {
        USimSettingsParamRowWidget* Row = CreateWidget<USimSettingsParamRowWidget>(
            this, USimSettingsParamRowWidget::StaticClass());
        Row->SetupParamRow(Param);
        ParamRowsBox->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, 2));
        ParamRows.Add(Row);
    }
}

void USimAddDeviceTabWidget::OnTypeChanged(FString /*SelectedItem*/, ESelectInfo::Type /*SelectionType*/)
{
    RebuildParamRows();
}

void USimAddDeviceTabWidget::OnAddClicked()
{
    OnAddRequested.Broadcast();
}
