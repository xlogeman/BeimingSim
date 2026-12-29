#include "Payload/Protocol/PayloadProtocol.h"
#include "Payload/Core/PayloadDeviceBase.h"
#include "Payload/Runtime/PayloadRuntimeState.h"
#include "GameFramework/Pawn.h"
#include "Payload/Protocol/PayloadJsonCodec.h"

namespace BeimingPayloadProtocol
{
    using EError = EPayloadErrorCode;

    std::string Dispatch(const APawn* Pawn, const std::string& Id, EPayloadOperation Op,
                         const std::string& Body, const std::string& Action)
    {
        check(IsInGameThread());
        FGuid Guid;
        if (Id.size() != 32 || !FGuid::ParseExact(UTF8_TO_TCHAR(Id.c_str()), EGuidFormats::Digits, Guid) || !Guid.IsValid())
            return ResultJson({ EError::InvalidParameter, TEXT("instance_id") });
        if (!IsValid(Pawn) || Pawn->IsActorBeingDestroyed())
            return ResultJson({ EError::DeviceNotFound, TEXT("vehicle_name") });
        auto* Runtime = UPayloadRuntimeState::Find(Pawn, Guid);
        auto* Device = Runtime ? Runtime->GetDevice() : nullptr;
        // ID 格式合法但查不到运行时实例，视为旧 ID 重放，要求重新查询槽位。
        if (!Device)
            return ResultJson({ EError::StaleInstance, TEXT("instance_id") });

        // 读属性无需经过能力声明，直接向设备查询。
        if (Op == EPayloadOperation::Properties)
        {
            FPayloadValues Values;
            const auto Read = Device->GetProperties(Values);
            return Read.IsOk() ? PropertiesJson(Values) : ResultJson(Read);
        }

        FPayloadCapabilities Caps;
        const auto Result = Device->GetCapabilities(Caps);
        if (!Result.IsOk()) return ResultJson(Result);
        if (Op == EPayloadOperation::Capabilities)
            return CapabilitiesJson(Caps);

        const bool bAction = Op == EPayloadOperation::Action;
        const FDefinitions* Definitions = &Caps.Properties;
        FString Name;
        if (bAction)
        {
            if (Action.empty() || Action.find('\0') != std::string::npos)
                return ResultJson({ EError::InvalidParameter, TEXT("action") });
            Name = UTF8_TO_TCHAR(Action.c_str());
            const auto* Spec = Caps.Actions.Find(Name);
            if (!Spec) return ResultJson({ EError::UnsupportedAction, Name });
            Definitions = &Spec->Parameters;
        }

        FPayloadValues Values;
        const auto Parsed = DecodeValues(Body, *Definitions, bAction, Values);
        if (!Parsed.IsOk()) return ResultJson(Parsed);
        return ResultJson(bAction ? Device->ExecuteAction(Name, Values) : Device->SetProperties(Values));
    }
}
