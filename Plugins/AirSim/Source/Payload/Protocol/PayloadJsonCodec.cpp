#include "Payload/Protocol/PayloadJsonCodec.h"
#include "Payload/Protocol/PayloadProtocol.h"
#include "Serialization/JsonSerializer.h"

namespace BeimingPayloadProtocol
{
    using EError = EPayloadErrorCode;
    using FObjectRef = TSharedRef<FJsonObject>;

    static const TCHAR* ErrorName(EError Code)
    {
        switch (Code)
        {
        case EError::Ok: return TEXT("OK");
        case EError::DeviceNotFound: return TEXT("DEVICE_NOT_FOUND");
        case EError::StaleInstance: return TEXT("STALE_INSTANCE");
        case EError::UnsupportedProperty: return TEXT("UNSUPPORTED_PROPERTY");
        case EError::UnsupportedAction: return TEXT("UNSUPPORTED_ACTION");
        case EError::ReadOnlyProperty: return TEXT("READ_ONLY_PROPERTY");
        case EError::InvalidParameter: return TEXT("INVALID_PARAMETER");
        case EError::OutOfRange: return TEXT("OUT_OF_RANGE");
        case EError::DeviceBusy: return TEXT("DEVICE_BUSY");
        case EError::DeviceFault: return TEXT("DEVICE_FAULT");
        default: return TEXT("INTERNAL_ERROR");
        }
    }

    static std::string Reply(FPayloadResult Result, FObjectRef Data = MakeShared<FJsonObject>())
    {
        auto Root = MakeShared<FJsonObject>();
        Root->SetNumberField(TEXT("protocol_version"), ProtocolVersion);
        Root->SetBoolField(TEXT("success"), Result.IsOk());
        Root->SetStringField(TEXT("error_code"), ErrorName(Result.Code));
        Root->SetStringField(TEXT("message"), Result.IsOk() ? FString() :
            FString::Printf(TEXT("%s: %s"), ErrorName(Result.Code), *Result.Field));
        Root->SetObjectField(TEXT("data"), Data);
        FString Json;
        FJsonSerializer::Serialize(Root, TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Json));
        return TCHAR_TO_UTF8(*Json);
    }

    static const TCHAR* WriteValue(FObjectRef Out, const FString& Name, const FPayloadValue& Value)
    {
        if (Value.IsType<bool>())
        {
            Out->SetBoolField(Name, Value.Get<bool>());
            return TEXT("bool");
        }
        if (Value.IsType<FString>())
        {
            Out->SetStringField(Name, Value.Get<FString>());
            return TEXT("string");
        }
        if (Value.IsType<int32>())
        {
            Out->SetNumberField(Name, Value.Get<int32>());
            return TEXT("int32");
        }
        Out->SetNumberField(Name, Value.Get<double>());
        return TEXT("double");
    }

    static FObjectRef Describe(const FDefinitions& Definitions, bool bProperties)
    {
        auto Out = MakeShared<FJsonObject>();
        for (const auto& Entry : Definitions)
        {
            const auto& Def = Entry.Value;
            auto Item = MakeShared<FJsonObject>();
            Item->SetStringField(TEXT("type"), WriteValue(Item, TEXT("default"), Def.DefaultValue));
            if (bProperties)
                Item->SetBoolField(TEXT("writable"), Def.bWritable);
            if (Def.Min) Item->SetNumberField(TEXT("min"), *Def.Min);
            if (Def.Max) Item->SetNumberField(TEXT("max"), *Def.Max);
            if (!Def.Unit.IsEmpty()) Item->SetStringField(TEXT("unit"), Def.Unit);
            Out->SetObjectField(Entry.Key, Item);
        }
        return Out;
    }

    // JSON numbers carry no int32/double tag. Decode against the mounted device's schema.
    static bool Decode(const FJsonValue& Input, const FPayloadValue& Type, FPayloadValue& Value)
    {
        if (Input.Type == EJson::Boolean && Type.IsType<bool>())
            Value.Set<bool>(Input.AsBool());
        else if (Input.Type == EJson::String && Type.IsType<FString>())
            Value.Set<FString>(Input.AsString());
        else if (Input.Type == EJson::Number && FMath::IsFinite(Input.AsNumber()))
        {
            const double N = Input.AsNumber();
            if (Type.IsType<double>())
                Value.Set<double>(N);
            else if (Type.IsType<int32>() && N >= MIN_int32 && N <= MAX_int32 && N == static_cast<int32>(N))
                Value.Set<int32>(static_cast<int32>(N));
            else
                return false;
        }
        else
            return false;
        return true;
    }

    std::string ResultJson(FPayloadResult Result)
    {
        return Reply(Result);
    }

    std::string PropertiesJson(const FPayloadValues& Values)
    {
        auto Data = MakeShared<FJsonObject>();
        for (const auto& Entry : Values)
            WriteValue(Data, Entry.Key, Entry.Value);
        return Reply({}, Data);
    }

    std::string CapabilitiesJson(const FPayloadCapabilities& Caps)
    {
        auto Data = MakeShared<FJsonObject>();
        Data->SetObjectField(TEXT("properties"), Describe(Caps.Properties, true));
        auto Actions = MakeShared<FJsonObject>();
        for (const auto& Entry : Caps.Actions)
        {
            auto Item = MakeShared<FJsonObject>();
            Item->SetObjectField(TEXT("parameters"), Describe(Entry.Value.Parameters, false));
            Actions->SetObjectField(Entry.Key, Item);
        }
        Data->SetObjectField(TEXT("actions"), Actions);
        return Reply({}, Data);
    }

    FPayloadResult DecodeValues(const std::string& Body, const FDefinitions& Definitions,
                                bool bAction, FPayloadValues& Values)
    {
        TSharedPtr<FJsonObject> Input;
        if (Body.find('\0') != std::string::npos ||
            !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(UTF8_TO_TCHAR(Body.c_str())), Input) || !Input)
            return { EError::InvalidParameter, bAction ? TEXT("params") : TEXT("properties") };
        Values.Reset();
        for (const auto& Entry : Input->Values)
        {
            const FString Key(MakeStringView(Entry.Key));
            const auto* Def = Definitions.Find(Key);
            if (!Def)
                return { bAction ? EError::InvalidParameter : EError::UnsupportedProperty, Key };
            if (!Decode(*Entry.Value, Def->DefaultValue, Values.Add(Key)))
                return { EError::InvalidParameter, Key };
        }
        return {};
    }
}
