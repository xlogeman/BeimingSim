#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Config/Types/SimSettingsTypes.h"

class UWorld;
class ASimHUD;

/**
 * settings.json 文件与 JSON 访问层：定位当前生效文件、解析/写回（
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

    bool PersistRoot(const TSharedPtr<FJsonObject>& Root) const;
    static bool ReplaceSettingsFile(const FString& Path, const FString& Text);

    /** 写入新文本 → 同步到 Settings 单例 */
    bool PersistSettingsText(const FString& NewText) const;

    /** 找到 ASimHUD 并原地重建 SimMode（API server 一并重启） */
    bool RecreateSimMode() const;

    // ---- JSON 路径工具：Path 中 "#<下标>" 表示数组元素 ----
    static TSharedPtr<FJsonObject> AsJsonObject(const TSharedPtr<FJsonValue>& Value);
    static TSharedPtr<FJsonObject> NavigateObject(const TSharedPtr<FJsonObject>& Root, const TArray<FString>& Path);
    static TSharedPtr<FJsonObject> NavigateOrCreateObject(const TSharedPtr<FJsonObject>& Root, const TArray<FString>& Path);

    /**
     * 单个参数写 JSON 字段（DeviceService 新增设备 / EntryService 写回共用）：
     * Type 0=bool（"true"/"1" 为真），Type 1=number（Atod），其余=字符串原样
     */
    static void ApplyParamToObject(const FSimSettingParam& Param, FJsonObject& Target);

    /**
     * 自定义 settings.json 序列化：2 空格缩进（引擎 PrettyJsonPrintPolicy 为 4 空格），
     * 数值以 %.12g 截断（去掉 0.040000000000000001 这类双精度展开尾巴，同时保留
     * 经纬度等需要的 12 位有效数字，%.12g 本身就是最短表示方向）。
     */
    static void SerializeSettings(const TSharedPtr<FJsonObject>& Root, FString& OutText);

private:
    static FString WriteJsonValue(const TSharedPtr<FJsonValue>& Value, int32 Depth, bool bPretty);
    static FString JsonEscape(const FString& Str);
    /** 当前生效 settings 文件与 SimMode 重建都挂在 ASimHUD 上（数据源头），缓存弱引用避免每次全场景扫描 */
    ASimHUD* FindHUD() const;
    mutable TWeakObjectPtr<ASimHUD> CachedHUD;
    UWorld* World = nullptr;
};
