#include "TargetPreviewService.h"
#include "Switch/UI/ControlTargetSwitchWidget.h"
#include "World/Services/MapSwitchService.h"
#include "Engine/Texture.h"

static UTexture* LoadPreviewTexture(const FString& EntryName)
{
    // 预览图约定：/Game/Previews/<条目名>.png 导入的纹理资产。
    // 资产名不允许空格（UE 导入 PNG 时自动把空格换成下划线），按同一规则配对
    const FString AssetName = EntryName.Replace(TEXT(" "), TEXT("_"));
    const FSoftObjectPath TexturePath(
        FString::Printf(TEXT("/Game/Previews/%s.%s"), *AssetName, *AssetName));
    if (UTexture* Texture = Cast<UTexture>(TexturePath.TryLoad()))
    {
        return Texture;
    }
    UE_LOG(LogTemp, Log, TEXT("ControlSwitcher: 未找到预览图 /Game/Previews/%s，条目 %s 显示占位底色"),
        *AssetName, *EntryName);
    return nullptr;
}

void FTargetPreviewService::Apply(UControlTargetSwitchWidget* MenuWidget,
    const TArray<FString>& DisplayNames, const TArray<FString>& CharacterNames,
    const FString& VehicleDisplayName, const UMapSwitchService* MapService,
    TArray<TObjectPtr<UTexture>>& CharacterThumbnails)
{
    if (!MenuWidget)
    {
        return;
    }
    // 全部条目预览图改为加载编辑器导入的截图（/Game/Previews/<名称>）：
    // 拍摄角度/光照在编辑器里一次性控制，运行期不再生成临时实例拍照。
    // 缺图的条目由条目控件显示占位底色，不影响其余条目
    for (int32 i = 0; i < DisplayNames.Num(); ++i)
    {
        MenuWidget->SetEntryThumbnail(i, LoadPreviewTexture(DisplayNames[i]));
    }
    // 人物缩略图数组保留：装备/背包面板的预览复用同一份
    CharacterThumbnails.Reset();
    for (int32 i = 0; i < CharacterNames.Num(); ++i)
    {
        UTexture* Texture = LoadPreviewTexture(CharacterNames[i]);
        CharacterThumbnails.Add(Texture);
        MenuWidget->SetCharacterThumbnail(i, Texture);
    }
    // 车辆类别目前固定一条（Index 恒 0）
    MenuWidget->SetVehicleThumbnail(0, LoadPreviewTexture(VehicleDisplayName));
    if (MapService)
    {
        for (int32 i = 0; i < MapService->GetDisplayNames().Num(); ++i)
        {
            MenuWidget->SetMapThumbnail(i, LoadPreviewTexture(MapService->GetDisplayNames()[i]));
        }
    }
}
