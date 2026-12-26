#pragma once

#include "CoreMinimal.h"
#include "Config/Types/SimSettingsTypes.h"
#include "Dom/JsonObject.h"

class FSimSettingsRepository;

/**
 * settings.json 条目模型：把 JSON 展开为面板可编辑的条目/参数，并实现写回策略
 * （必备传感器 Enabled 强约束、相机 FOV 伪参数）。只负责落盘，生效由调用方统一热换装。
 * 读写文件时通过 FSimSettingsRepository，不直接访问 UI 或 World。
 * 设备增删在同目录 FSimSettingsDeviceService，类型默认参数模板在 FSimSettingsDeviceTemplates
 * （必备传感器判定 IsEssentialSensorType 也定义在那里，本类共用同一策略）。
 */
class FSimSettingsEntryService
{
public:
    // 仅修改调用方的草稿，失败时由调用方丢弃整份草稿。
    static bool StageApplyEntryParams(const TSharedPtr<FJsonObject>& Root,
        const FSimSettingsEntry& Entry,
        const TArray<FSimSettingParam>& Params);

    explicit FSimSettingsEntryService(FSimSettingsRepository& InRepository) : Repository(InRepository) {}

    void GetEntryList(TArray<FSimSettingsEntry>& OutEntries) const;
    void GetEntryParams(const FSimSettingsEntry& Entry, TArray<FSimSettingParam>& OutParams) const;
    /**
     * 写回某个条目的参数（Type==3 的只读项自动跳过）。
     * 只落盘不生效，由调用方在全部条目写完后统一热换装。
     */
    bool ApplyEntryParams(const FSimSettingsEntry& Entry, const TArray<FSimSettingParam>& Params);

private:
    FSimSettingsRepository& Repository;
};
