#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"

class UWorld;

/**
 * settings.json 文件与 JSON 访问层：定位当前生效文件、解析/写回（.bak 备份、
 * 同步 AirLib Settings 单例）以及原地重建 SimMode。只依赖 UWorld，不依赖任何 UI。
 */
class FSimSettingsRepository
{
public:
    explicit FSimSettingsRepository(UWorld* InWorld) : World(InWorld) {}

    /** 当前实际生效的 settings.json 路径（找不到返回空串） */
    FString GetSettingsFilePath() const;

    /** 解析当前 settings.json 为 UE JSON 根对象，失败返回空并填 OutError */
    TSharedPtr<FJsonObject> LoadSettingsRoot(FString* OutError = nullptr) const;

    /** 备份现有文件（.bak）→ 写入新文本 → 同步到 Settings 单例 */
    bool PersistSettingsText(const FString& NewText) const;

    /** 找到 ASimHUD 并原地重建 SimMode（API server 一并重启） */
    bool RecreateSimMode() const;

    // ---- JSON 路径工具：Path 中 "#<下标>" 表示数组元素 ----
    static TSharedPtr<FJsonObject> AsJsonObject(const TSharedPtr<FJsonValue>& Value);
    static TSharedPtr<FJsonObject> NavigateObject(const TSharedPtr<FJsonObject>& Root, const TArray<FString>& Path);
    static TSharedPtr<FJsonObject> NavigateOrCreateObject(const TSharedPtr<FJsonObject>& Root, const TArray<FString>& Path);

private:
    UWorld* World = nullptr;
};
