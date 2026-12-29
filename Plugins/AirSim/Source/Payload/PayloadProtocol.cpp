#include "Payload/PayloadProtocol.h"
#include "Payload/Core/PayloadDeviceBase.h"
#include "Payload/PayloadRuntimeState.h"
#include "GameFramework/Pawn.h"
#include "Serialization/JsonSerializer.h"

namespace BeimingPayloadProtocol
{
    using EError = EPayloadErrorCode;
    using FObjectRef = TSharedRef<FJsonObject>;
    using FDefinitions = TMap<FString, FPayloadPropertyDefinition>;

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
        Root->SetNumberField(TEXT("protocol_version"), FPayloadCapabilities::ProtocolVersion);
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

    std::string Dispatch(const APawn* Pawn, const std::string& Id, EPayloadOperation Op,
                         const std::string& Body, const std::string& Action)
    {
        check(IsInGameThread());
        FGuid Guid;
        if (Id.size() != 32 || !FGuid::ParseExact(UTF8_TO_TCHAR(Id.c_str()), EGuidFormats::Digits, Guid) || !Guid.IsValid())
            return Reply({ EError::InvalidParameter, TEXT("instance_id") });
        if (!IsValid(Pawn) || Pawn->IsActorBeingDestroyed())
            return Reply({ EError::DeviceNotFound, TEXT("vehicle_name") });
        auto* Runtime = UPayloadRuntimeState::Find(Pawn, Guid);
        auto* Device = Runtime ? Runtime->GetDevice() : nullptr;
        if (!Device)
            return Reply({ EError::StaleInstance, TEXT("instance_id") });

        auto Data = MakeShared<FJsonObject>();
        if (Op == EPayloadOperation::Properties)
        {
            FPayloadValues Values;
            const auto Result = Device->GetProperties(Values);
            if (!Result.IsOk()) return Reply(Result);
            for (const auto& Entry : Values)
                WriteValue(Data, Entry.Key, Entry.Value);
            return Reply({}, Data);
        }

        FPayloadCapabilities Caps;
        const auto Result = Device->GetCapabilities(Caps);
        if (!Result.IsOk()) return Reply(Result);
        if (Op == EPayloadOperation::Capabilities)
        {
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

        const bool bAction = Op == EPayloadOperation::Action;
        const FDefinitions* Definitions = &Caps.Properties;
        FString Name;
        if (bAction)
        {
            if (Action.empty() || Action.find('\0') != std::string::npos)
                return Reply({ EError::InvalidParameter, TEXT("action") });
            Name = UTF8_TO_TCHAR(Action.c_str());
            const auto* Spec = Caps.Actions.Find(Name);
            if (!Spec) return Reply({ EError::UnsupportedAction, Name });
            Definitions = &Spec->Parameters;
        }

        TSharedPtr<FJsonObject> Input;
        if (Body.find('\0') != std::string::npos ||
            !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(UTF8_TO_TCHAR(Body.c_str())), Input) || !Input)
            return Reply({ EError::InvalidParameter, bAction ? TEXT("params") : TEXT("properties") });
        FPayloadValues Values;
        for (const auto& Entry : Input->Values)
        {
            const FString Key(MakeStringView(Entry.Key));
            const auto* Def = Definitions->Find(Key);
            if (!Def)
                return Reply({ bAction ? EError::InvalidParameter : EError::UnsupportedProperty, Key });
            if (!Decode(*Entry.Value, Def->DefaultValue, Values.Add(Key)))
                return Reply({ EError::InvalidParameter, Key });
        }
        return Reply(bAction ? Device->ExecuteAction(Name, Values) : Device->SetProperties(Values));
    }
}
