#include "TargetPreviewService.h"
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

TArray<FControlTargetEntryData> FTargetPreviewService::BuildEntries(const TArray<FString>& Names,
    const TMap<FString, FDroneModelInfo>* ModelInfos)
{
    TArray<FControlTargetEntryData> Entries;
    Entries.Reserve(Names.Num());
    for (const FString& Name : Names)
    {
        auto& Entry = Entries.AddDefaulted_GetRef();
        Entry.Name = Name;
        Entry.Thumbnail = LoadPreviewTexture(Name);
        if (const auto* Info = ModelInfos ? ModelInfos->Find(Name) : nullptr)
        {
            Entry.Description = Info->Description;
            Entry.Params = Info->Params;
        }
    }
    return Entries;
}
