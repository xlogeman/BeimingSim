#pragma once

#include "CoreMinimal.h"

class FJsonObject;
class FSimSettingsEditSession;
class FSimSettingsRepository;

struct FSimSettingsSaveService
{
    static bool Save(const FSimSettingsRepository& Repository, const FSimSettingsEditSession& Session, FString& Error);
    // Draft 必须是独立副本。失败时丢弃，不写文件、不触发运行时更新。
    static bool Stage(const TSharedPtr<FJsonObject>& Draft, const FSimSettingsEditSession& Session, FString& Error);
};
