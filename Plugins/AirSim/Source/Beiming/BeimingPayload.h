#pragma once

// BEIMING patch: 外设挂载/卸下/分离共享核心（自有文件）。
// WorldSimApi 的 RPC 接口（detachPayload/detachAllPayloads/getPayloadStatus/mountPayload）
// 与游戏侧 DronePayloadService 共用本文件，避免逻辑被复制两份。
// 语义约定（与 UI 面板/外部协议三方一致）：
//   卸下 (Unmount)  —— 外设从场景中直接消失，槽位清空（游戏侧 UI 专用）；
//   分离 (Detach)  —— 生成独立落地实体（开物理、继承机体速度，永久保留），
//                       槽位同样清空（仅外部 RPC detachPayload 触发）；
//   装入 (Mount)     —— 槽位全新生成装入，绝不回收之前抛出/卸下的实体。
// 槽位组件始终挂接在机体根组件上，仅切换网格体/可见性，不再做 detach/attach 往复。
// 所有函数【必须在游戏线程内调用】——组件挂接、生成 Actor、物理开关、质量赋值均非线程安全。
// 槽位与设备定义见 Source/Payload/。

#include "CoreMinimal.h"

#include <string>

class APawn;
class UStaticMesh;

struct FPayloadSlotSnapshot
{
    FString SlotName;
    bool bMounted = false;
    FString AssetName;
    float MassKg = 0.f;
    FString Type = TEXT("none");
    FString DeviceId;
    FString DisplayName;
    FGuid InstanceId;
    FString State = TEXT("none");
};

// BEIMING patch: 挂载状态变更广播——任一槽位卸下/分离/装入成功后触发，
// 供游戏侧 UI（如外设挂载面板）订阅刷新，外部 RPC 改变状态时界面无需重开。
DECLARE_MULTICAST_DELEGATE(FOnBeimingPayloadChanged);

// BEIMING patch: AIRSIM_API 导出——BeimingSim 模块的游戏侧服务直接调用
struct AIRSIM_API FBeimingPayload
{
    /** 挂载状态变更通知（游戏线程内触发；广播时槽位已是新状态） */
    static FOnBeimingPayloadChanged OnPayloadChanged;

    /** 单槽位卸下（外设从场景消失）：清空槽位网格体/材质/可见性并清除质量覆盖。
     *  槽位无网格体时返回 false 并记 Error。 */
    static bool UnmountSlot(const APawn* Pawn, const FName& SlotName, const FString& SocketName, FString& Error);

    /** 单槽位分离（外部 RPC detachPayload 语义）：以槽位当前世界变换生成一个独立的
     *  AStaticMeshActor 落体实体（按挂载网格体查 PayloadDeviceCatalog.h 映射表赋质量 kg、
     *  开物理、继承 UeVelocity，永久保留在场景），随后清空槽位（同卸下）。
     *  槽位无网格体时返回 false 并记 Error。
     *  先设质量再开物理：开物理瞬间质量即生效，避免用默认密度算碰撞冲量。 */
    static bool DetachSlot(const APawn* Pawn, const FName& SlotName, const FString& SocketName,
                             const FVector& UeVelocity, FString& Error);

    /** 单槽位装入（重新生成语义）：槽位组件保持挂接，装入 NewMesh。
     *  RelativeTransform 传源蓝图槽位的相对变换时按传入值复位
     *  （"BP 里怎么设就什么样"，RPC 挂载路径）；传 Identity 则沿用槽位
     *  当前相对变换（由 DroneAppearanceApplier 按当前机型蓝图同步）。
     *  NewMesh 为 nullptr 时保留槽位当前网格体（无实际换装效果，防御性容错）。
     *  质量按装入网格体查 PayloadDeviceCatalog.h 映射表恢复（kg, 未登记默认 1）。
     *  掉落在外的旧实体不回收（重新生成语义，现场遗留）。
     *  槽位不存在时返回 false 并记 Error；已有挂载时视为"换装"继续执行。 */
    static bool MountOneSlot(APawn* Pawn, const FName& SlotName, const FString& SocketName,
                             UStaticMesh* NewMesh, const FTransform& RelativeTransform, FString& Error);

    static void InitializeSlots(const APawn* Pawn);
    static void GetSlotSnapshots(const APawn* Pawn, TArray<FPayloadSlotSnapshot>& Out);

    /** 拼装挂载状态 JSON（与 getPayloadStatus 契约一致）：
     *  slots 保留 name/mounted/asset/mass/dropped，追加 type/device_id/display_name/instance_id/state。
     *  mounted = 槽位有网格体（槽位恒挂接）；dropped 恒为 false（保留字段兼容旧客户端）。
     *  Pawn 为空时按槽位顺序输出空挂状态。 */
    static void BuildSlotStatusJson(const APawn* Pawn, const FString& VehicleName, std::string& OutJson);
};
