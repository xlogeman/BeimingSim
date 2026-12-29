#include "FlyingPawn.h"
#include "Beiming/BeimingPayload.h"
#include "Components/StaticMeshComponent.h"
#include "AirBlueprintLib.h"
#include "common/CommonStructs.hpp"
#include "common/Common.hpp"

AFlyingPawn::AFlyingPawn()
{
    init_id_ = pawn_events_.getActuatorSignal().connect_member(this, &AFlyingPawn::initializeRotors);
    pawn_events_.getActuatorSignal().connect_member(this, &AFlyingPawn::setRotorSpeed);
}

void AFlyingPawn::BeginPlay()
{
    Super::BeginPlay();
}

void AFlyingPawn::initializeForBeginPlay()
{
    // Only the live AirSim vehicle, never temporary appearance templates.
    FBeimingPayload::InitializeSlots(this);

    // BEIMING patch: 蓝图中相机子 Actor 组件可被删除, 组件/子 Actor 缺失时保持 nullptr
    auto bindCamera = [this](APIPCamera*& target, const TCHAR* componentName) {
        target = nullptr;
        if (UChildActorComponent* component =
                UAirBlueprintLib::GetActorComponent<UChildActorComponent>(this, componentName)) {
            target = Cast<APIPCamera>(component->GetChildActor());
        }
    };
    bindCamera(camera_front_right_, TEXT("FrontRightCamera"));
    bindCamera(camera_front_left_, TEXT("FrontLeftCamera"));
    bindCamera(camera_front_center_, TEXT("FrontCenterCamera"));
    bindCamera(camera_back_center_, TEXT("BackCenterCamera"));
    bindCamera(camera_bottom_center_, TEXT("BottomCenterCamera"));
}

void AFlyingPawn::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    pawn_events_.getPawnTickSignal().emit(DeltaSeconds);
}

void AFlyingPawn::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    camera_front_right_ = nullptr;
    camera_front_left_ = nullptr;
    camera_front_center_ = nullptr;
    camera_back_center_ = nullptr;
    camera_bottom_center_ = nullptr;

    pawn_events_.getActuatorSignal().disconnect_all();
    rotating_movements_.Empty();

    Super::EndPlay(EndPlayReason);
}

const common_utils::UniqueValueMap<std::string, APIPCamera*> AFlyingPawn::getCameras() const
{
    common_utils::UniqueValueMap<std::string, APIPCamera*> cameras;
    // BEIMING patch: 蓝图相机可被删除, 空指针不入表, 避免 PawnSimApi 遍历时解引用 nullptr
    if (camera_front_center_) {
        cameras.insert_or_assign("front_center", camera_front_center_);
        cameras.insert_or_assign("0", camera_front_center_);
        cameras.insert_or_assign("", camera_front_center_);
        cameras.insert_or_assign("fpv", camera_front_center_);
    }
    if (camera_front_right_) {
        cameras.insert_or_assign("front_right", camera_front_right_);
        cameras.insert_or_assign("1", camera_front_right_);
    }
    if (camera_front_left_) {
        cameras.insert_or_assign("front_left", camera_front_left_);
        cameras.insert_or_assign("2", camera_front_left_);
    }
    if (camera_bottom_center_) {
        cameras.insert_or_assign("bottom_center", camera_bottom_center_);
        cameras.insert_or_assign("3", camera_bottom_center_);
    }
    if (camera_back_center_) {
        cameras.insert_or_assign("back_center", camera_back_center_);
        cameras.insert_or_assign("4", camera_back_center_);
    }

    return cameras;
}

void AFlyingPawn::NotifyHit(class UPrimitiveComponent* MyComp, class AActor* Other, class UPrimitiveComponent* OtherComp, bool bSelfMoved, FVector HitLocation,
                            FVector HitNormal, FVector NormalImpulse, const FHitResult& Hit)
{
    pawn_events_.getCollisionSignal().emit(MyComp, Other, OtherComp, bSelfMoved, HitLocation, HitNormal, NormalImpulse, Hit);
}

void AFlyingPawn::setRotorSpeed(const std::vector<MultirotorPawnEvents::RotorActuatorInfo>& rotor_infos)
{
    for (auto rotor_index = 0; rotor_index < rotor_infos.size(); ++rotor_index) {
        auto comp = rotating_movements_[rotor_index];
        if (comp != nullptr) {
            comp->RotationRate.Yaw =
                rotor_infos.at(rotor_index).rotor_speed * rotor_infos.at(rotor_index).rotor_direction *
                180.0f / M_PIf * RotatorFactor;
        }
    }
}

void AFlyingPawn::initializeRotors(const std::vector<MultirotorPawnEvents::RotorActuatorInfo>& rotor_infos)
{
    for (auto i = 0; i < rotor_infos.size(); ++i) {
        rotating_movements_.Add(UAirBlueprintLib::GetActorComponent<URotatingMovementComponent>(this, TEXT("Rotation") + FString::FromInt(i)));
    }
    pawn_events_.getActuatorSignal().disconnect(init_id_);
}
