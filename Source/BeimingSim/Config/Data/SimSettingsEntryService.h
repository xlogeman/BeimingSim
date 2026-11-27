#pragma once

#include "CoreMinimal.h"
#include "Config/Types/SimSettingsTypes.h"
#include "Dom/JsonObject.h"

class FSimSettingsRepository;

/**
 * settings.json 条目模型：把 JSON 展开为面板可编辑的条目/参数，并实现写回策略
 * （必备传感器 Enabled 强约束、相机 FOV 伪参数、可选 ClockSpeed）。
 * 读写文件时通过 FSimSettingsRepository，不直接访问 UI 或 World。
 */
class FSimSettingsEntryService
{
public:
    explicit FSimSettingsEntryService(FSimSettingsRepository& InRepository) : Repository(InRepository) {}

    void GetEntryList(TArray<FSimSettingsEntry>& OutEntries) const;
    void GetEntryParams(const FSimSettingsEntry& Entry, TArray<FSimSettingParam>& OutParams) const;
    bool ApplyEntryParams(const FSimSettingsEntry& Entry, const TArray<FSimSettingParam>& Params,
        float ClockSpeed = -1.f);

    /** 值字符串类型探测：0=布尔 1=数值 2=字符串 */
    static int32 DetectValueType(const FString& Value);

private:
    FSimSettingsRepository& Repository;
};
