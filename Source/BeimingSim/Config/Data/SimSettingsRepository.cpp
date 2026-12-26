#include "Config/Data/SimSettingsRepository.h"

#include "Core/ActorQuery.h"
#include "EngineUtils.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#include "SimHUD/SimHUD.h"
#include "common/Settings.hpp"

FString FSimSettingsRepository::JsonEscape(const FString& Str)
{
    FString Out;
    Out.Reserve(Str.Len() + 8);
    for (const TCHAR C : Str)
    {
        switch (C)
        {
        case TEXT('"'):  Out += TEXT("\\\""); break;
        case TEXT('\\'): Out += TEXT("\\\\"); break;
        case TEXT('\b'): Out += TEXT("\\b"); break;
        case TEXT('\f'): Out += TEXT("\\f"); break;
        case TEXT('\n'): Out += TEXT("\\n"); break;
        case TEXT('\r'): Out += TEXT("\\r"); break;
        case TEXT('\t'): Out += TEXT("\\t"); break;
        default:
            // 控制字符按 \u00XX 转义，其余（含中文）原样输出
            if (static_cast<uint32>(C) < 0x20)
            {
                Out += FString::Printf(TEXT("\\u%04x"), static_cast<uint32>(C));
            }
            else
            {
                Out += C;
            }
            break;
        }
    }
    return Out;
}

FString FSimSettingsRepository::WriteJsonValue(const TSharedPtr<FJsonValue>& Value, int32 Depth, bool bPretty)
{
    const FString Indent(bPretty ? FString::ChrN(Depth * 2, TEXT(' ')) : TEXT(""));
    const FString IndentInner(bPretty ? FString::ChrN((Depth + 1) * 2, TEXT(' ')) : TEXT(""));
    const FString NewLine(bPretty ? TEXT("\n") : TEXT(""));

    switch (Value->Type)
    {
    case EJson::Object:
    {
        const TSharedPtr<FJsonObject> Obj = Value->AsObject();
        if (!Obj.IsValid() || Obj->Values.Num() == 0)
        {
            return TEXT("{}");
        }
        FString Out = TEXT("{") + NewLine;
        bool bFirst = true;
        for (const auto& Pair : Obj->Values)
        {
            if (!bFirst)
            {
                Out += TEXT(",") + NewLine;
            }
            bFirst = false;
            Out += IndentInner + TEXT("\"") + JsonEscape(FString(Pair.Key.Len(), *Pair.Key)) + TEXT("\": ")
                + WriteJsonValue(Pair.Value, Depth + 1, bPretty);
        }
        return Out + NewLine + Indent + TEXT("}");
    }
    case EJson::Array:
    {
        const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
        if (!Value->TryGetArray(Arr) || !Arr || Arr->Num() == 0)
        {
            return TEXT("[]");
        }
        FString Out = TEXT("[") + NewLine;
        for (int32 i = 0; i < Arr->Num(); ++i)
        {
            Out += IndentInner + WriteJsonValue((*Arr)[i], Depth + 1, bPretty);
            Out += (i + 1 < Arr->Num() ? TEXT(",") : TEXT("")) + NewLine;
        }
        return Out + Indent + TEXT("]");
    }
    case EJson::Boolean:
        return Value->AsBool() ? TEXT("true") : TEXT("false");
    case EJson::Number:
    {
        // 先用 %.12g 截去双精度展开尾巴（0.040000000000000001 → 0.04）；
        // 若截断后读回不再是同一个 double（原值需要 >12 位有效数字，如高精度经纬度），
        // 自动改用 %.17g 输出（double 往返无损的位数），保证不丢精度
        const double Num = Value->AsNumber();
        const FString Truncated = FString::Printf(TEXT("%.12g"), Num);
        double RoundTrip = 0;
        if (LexTryParseString(RoundTrip, *Truncated) && RoundTrip == Num)
        {
            return Truncated;
        }
        return FString::Printf(TEXT("%.17g"), Num);
    }
    case EJson::String:
        return TEXT("\"") + JsonEscape(Value->AsString()) + TEXT("\"");
    case EJson::Null:
    default:
        return TEXT("null");
    }
}

void FSimSettingsRepository::SerializeSettings(const TSharedPtr<FJsonObject>& Root, FString& OutText)
{
    if (!Root.IsValid())
    {
        OutText.Reset();
        return;
    }
    OutText = WriteJsonValue(MakeShared<FJsonValueObject>(Root), 0, true) + TEXT("\n");
}

ASimHUD* FSimSettingsRepository::FindHUD() const
{
    if (ASimHUD* Cached = CachedHUD.Get())
    {
        return Cached;
    }
    if (!World)
    {
        return nullptr;
    }
    ASimHUD* HUD = BeimingQuery::FindFirstActor<ASimHUD>(World);
    CachedHUD = HUD;
    return HUD;
}

FString FSimSettingsRepository::GetSettingsFilePath() const
{
    if (ASimHUD* HUD = FindHUD())
    {
        return HUD->getSettingsFilePath();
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

bool FSimSettingsRepository::PersistRoot(const TSharedPtr<FJsonObject>& Root) const
{
    FString Text;
    SerializeSettings(Root, Text);
    return PersistSettingsText(Text);
}

bool FSimSettingsRepository::ReplaceSettingsFile(const FString& Path, const FString& Text)
{
    // 先校验序列化结果，再写同目录临时文件。禁止先删除原文件或跨卷复制。
    TSharedPtr<FJsonObject> Verified;
    if (Path.IsEmpty() || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Verified) || !Verified)
    {
        return false;
    }
    const FString Dest = FPaths::ConvertRelativePathToFull(Path);
    const FString Temp = Dest + TEXT(".") + FGuid::NewGuid().ToString() + TEXT(".tmp");
    bool bReplaced = false;
    if (FFileHelper::SaveStringToFile(Text, *Temp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
    {
#if PLATFORM_WINDOWS
        bReplaced = ::MoveFileExW(*Temp, *Dest, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
        bReplaced = IFileManager::Get().Move(*Dest, *Temp, true);
#endif
    }
    if (!bReplaced)
    {
        IFileManager::Get().Delete(*Temp);
    }
    return bReplaced;
}

bool FSimSettingsRepository::PersistSettingsText(const FString& NewText) const
{
    const FString JsonPath = GetSettingsFilePath();
    if (JsonPath.IsEmpty())
    {
        UE_LOG(LogTemp, Warning, TEXT("SimConfig: 无法定位 settings.json，放弃写回"));
        return false;
    }

    if (!ReplaceSettingsFile(JsonPath, NewText))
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
    if (ASimHUD* HUD = FindHUD())
    {
        HUD->RecreateSimMode();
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

void FSimSettingsRepository::ApplyParamToObject(const FSimSettingParam& Param, FJsonObject& Target)
{
    switch (Param.Type)
    {
    case 0:
        // "true"/"1" 都算真（不能 Atod，"true" 会解析成 0）
        Target.SetBoolField(Param.Key,
            Param.RawValue == TEXT("true") || Param.RawValue == TEXT("1"));
        break;
    case 1:
        Target.SetNumberField(Param.Key, FCString::Atod(*Param.RawValue));
        break;
    default:
        Target.SetStringField(Param.Key, Param.RawValue);
        break;
    }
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
