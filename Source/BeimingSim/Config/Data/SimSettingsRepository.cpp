#include "Config/Data/SimSettingsRepository.h"

#include "EngineUtils.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#include "SimHUD/SimHUD.h"
#include "common/Settings.hpp"

FString FSimSettingsRepository::GetSettingsFilePath() const
{
    if (!World)
    {
        return FString();
    }
    for (TActorIterator<ASimHUD> It(World); It; ++It)
    {
        return It->getSettingsFilePath();
    }
    return FString();
}

TSharedPtr<FJsonObject> FSimSettingsRepository::LoadSettingsRoot(FString* OutError) const
{
    const FString JsonPath = GetSettingsFilePath();
    FString Text;
    if (JsonPath.IsEmpty() || !FFileHelper::LoadFileToString(Text, *JsonPath))
    {
        if (OutError) *OutError = TEXT("无法读取 settings.json（") + JsonPath + TEXT("）");
        return nullptr;
    }
    TSharedPtr<FJsonObject> Root;
    const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
    if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
    {
        if (OutError) *OutError = TEXT("settings.json 解析失败");
        return nullptr;
    }
    return Root;
}

bool FSimSettingsRepository::PersistSettingsText(const FString& NewText) const
{
    const FString JsonPath = GetSettingsFilePath();
    if (JsonPath.IsEmpty())
    {
        UE_LOG(LogTemp, Warning, TEXT("SimConfig: 无法定位 settings.json，放弃写回"));
        return false;
    }

    // 写前备份，防止写坏后无配置可用（AirSim 读不到合法 settings 会自动生成默认文件）
    IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
    PlatformFile.CopyFile(*(JsonPath + TEXT(".bak")), *JsonPath);
    if (!FFileHelper::SaveStringToFile(NewText, *JsonPath))
    {
        UE_LOG(LogTemp, Warning, TEXT("SimConfig: settings.json 写入失败"));
        return false;
    }

    // 同步到 Settings 单例（nlohmann doc_），保证后续 ClockSpeed 写回 / 重建读到的内容一致
    msr::airlib::Settings::loadJSonString(TCHAR_TO_UTF8(*NewText));
    return true;
}

bool FSimSettingsRepository::RecreateSimMode() const
{
    if (!World)
    {
        UE_LOG(LogTemp, Warning, TEXT("SimConfig: 未找到 World，SimMode 未重建"));
        return false;
    }
    for (TActorIterator<ASimHUD> It(World); It; ++It)
    {
        It->RecreateSimMode();
        return true;
    }
    UE_LOG(LogTemp, Warning, TEXT("SimConfig: 未找到 ASimHUD，SimMode 未重建"));
    return false;
}

TSharedPtr<FJsonObject> FSimSettingsRepository::AsJsonObject(const TSharedPtr<FJsonValue>& Value)
{
    const TSharedPtr<FJsonObject>* Obj = nullptr;
    if (Value.IsValid() && Value->TryGetObject(Obj) && Obj)
    {
        return *Obj;
    }
    return nullptr;
}

TSharedPtr<FJsonObject> FSimSettingsRepository::NavigateObject(const TSharedPtr<FJsonObject>& Root, const TArray<FString>& Path)
{
    TSharedPtr<FJsonValue> Current = MakeShared<FJsonValueObject>(Root);
    for (const FString& Key : Path)
    {
        if (!Current.IsValid())
        {
            return nullptr;
        }
        if (Key.StartsWith(TEXT("#")))
        {
            const TArray<TSharedPtr<FJsonValue>>* Array = nullptr;
            if (!Current->TryGetArray(Array) || !Array)
            {
                return nullptr;
            }
            const int32 Index = FCString::Atoi(*Key.Mid(1));
            if (!Array->IsValidIndex(Index))
            {
                return nullptr;
            }
            Current = (*Array)[Index];
        }
        else
        {
            const TSharedPtr<FJsonObject> Obj = AsJsonObject(Current);
            if (!Obj.IsValid())
            {
                return nullptr;
            }
            TSharedPtr<FJsonValue> Field = Obj->TryGetField(Key);
            if (!Field.IsValid())
            {
                return nullptr;
            }
            Current = Field;
        }
    }
    return AsJsonObject(Current);
}

TSharedPtr<FJsonObject> FSimSettingsRepository::NavigateOrCreateObject(const TSharedPtr<FJsonObject>& Root, const TArray<FString>& Path)
{
    TSharedPtr<FJsonValue> Current = MakeShared<FJsonValueObject>(Root);
    for (const FString& Key : Path)
    {
        if (Key.StartsWith(TEXT("#")))
        {
            return nullptr;
        }
        const TSharedPtr<FJsonObject> Obj = AsJsonObject(Current);
        if (!Obj.IsValid())
        {
            return nullptr;
        }
        TSharedPtr<FJsonObject> Next;
        TSharedPtr<FJsonValue> Field = Obj->TryGetField(Key);
        if (Field.IsValid())
        {
            Next = AsJsonObject(Field);
            if (!Next.IsValid())
            {
                return nullptr;
            }
        }
        else
        {
            Next = MakeShared<FJsonObject>();
            Obj->SetObjectField(Key, Next);
        }
        Current = MakeShared<FJsonValueObject>(Next);
    }
    return AsJsonObject(Current);
}
