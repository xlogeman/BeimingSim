#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PayloadGimbalFollow.generated.h"

class UStaticMeshComponent;

// 每架载具共享一个跟随源。槽位只借用旋转，卸载时还原安装角。
UCLASS(Transient)
class UPayloadGimbalFollow : public UActorComponent
{
    GENERATED_BODY()
public:
    UPayloadGimbalFollow();
    static UPayloadGimbalFollow* ForVehicle(AActor* Vehicle);
    void SetCamera(AActor* Source);
    void Mount(UStaticMeshComponent* Slot);
    void Unmount(UStaticMeshComponent* Slot);
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

private:
    void UpdateRotation();
    TWeakObjectPtr<AActor> Camera;
    TMap<TWeakObjectPtr<UStaticMeshComponent>, FRotator> Mounts;
};
