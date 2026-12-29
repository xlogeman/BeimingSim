#pragma once

#include "CoreMinimal.h"
#include "Payload/Core/PayloadCapabilities.h"
#include "PayloadDeviceBase.generated.h"

class APawn;
class UStaticMeshComponent;
class UPayloadRuntimeState;

// 仅限游戏线程。基类实现挂载后为待机态，不声明任何能力。
UCLASS(Transient)
class AIRSIM_API UPayloadDeviceBase : public UObject
{
    GENERATED_BODY()
public:
    FPayloadResult GetCapabilities(FPayloadCapabilities& Out) const;
    FPayloadResult GetProperties(FPayloadValues& Out) const;
    FPayloadResult SetProperties(const FPayloadValues& Changes);
    FPayloadResult ExecuteAction(const FString& Name, const FPayloadValues& Params = {});

protected:
    // 宿主跟随物理实体变化，分离后槽位与载具访问随即失效。
    UStaticMeshComponent* GetHostComponent() const;
    bool IsDetached() const;
    bool IsMounted() const;
    UStaticMeshComponent* GetSlotComponent() const;
    APawn* GetVehiclePawn() const;
    FGuid GetInstanceId() const;
    bool SetWorkState(EPayloadWorkState State);

    using FAction = TFunction<FPayloadResult(const FPayloadValues&)>;
    // 可选：整批提交前对合并后的完整候选状态做无副作用校验。
    using FPropertyValidator = TFunction<FPayloadResult(const FPayloadValues&)>;
    void SetPropertyValidator(FPropertyValidator Validator) { ValidateProperties = MoveTemp(Validator); }
    bool RegisterProperty(const FString& Name, const FPayloadPropertyDefinition& Definition);
    bool RegisterAction(const FString& Name, const FPayloadActionDefinition& Definition, FAction Handler);
    virtual void OnMounted() {}
    virtual void OnUnmounted() {}
    // 宿主已变更，状态与资源保持存活直到最终释放。
    virtual void OnDetached() {}
    virtual void OnPropertiesChanged(const FPayloadValues& Changes) {}
    // 设备侧主动更新，也可用于发布只读遥测属性。
    FPayloadResult Publish(const FString& Name, const FPayloadValue& Value);
    const FPayloadValues& Values() const { return Current; }

private:
    friend class UPayloadRuntimeState;
    friend class FPayloadCapabilityTest;
    UPayloadRuntimeState* LiveRuntime() const;
    UPayloadRuntimeState* MountedRuntime() const;
    FPayloadCapabilities Capabilities;
    FPayloadValues Current;
    FPropertyValidator ValidateProperties;
    TMap<FString, FAction> Handlers;
};
