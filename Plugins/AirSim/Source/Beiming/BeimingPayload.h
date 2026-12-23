#pragma once

// BEIMING patch: 外设挂载/投放共享核心（自有文件）。
// WorldSimApi 的 RPC 接口（dropPayload/dropAllPayloads/getPayloadStatus/mountPayload）
// 与游戏侧 DronePayloadService 共用本文件，避免投放/挂载逻辑被复制两份。
// 所有函数【必须在游戏线程内调用】——组件挂接、物理开关、质量赋值均非线程安全。
// 槽位名单与质量真源见 Source/PayloadSlots.h。

#include "CoreMinimal.h"

#include <string>

class APawn;
class UStaticMesh;

// BEIMING patch: AIRSIM_API 导出——BeimingSim 模块的游戏侧服务直接调用
struct AIRSIM_API FBeimingPayload
{
    /** 单槽位投放：按挂载网格体查 PayloadSlots.h 映射表赋质量 (kg, 未登记默认 1)
     *  并脱离机体开物理、继承 UeVelocity。槽位无网格体/已投放时返回 false 并记 Error。
     *  先设质量再开物理：开物理瞬间质量即生效，避免用默认密度算碰撞冲量。 */
    static bool DropOneSlot(const APawn* Pawn, const FName& SlotName, const FString& SocketName,
                            const FVector& UeVelocity, FString& Error);

    /** 单槽位挂载（重新生成语义）：把槽位组件挂回机体根组件、按 RelativeTransform
     *  复位、装入 NewMesh 并关物理。RelativeTransform 传源蓝图槽位的相对变换
     *  即"BP 里怎么设就什么样"；传 Identity 则回退投放时记录的挂载态缓存。
     *  NewMesh 为 nullptr 时保留槽位当前网格体并复位挂接（投弹后即恢复原挂载）。
     *  质量按挂载网格体查 PayloadSlots.h 映射表恢复（kg, 未登记默认 1）。
     *  槽位不存在时返回 false 并记 Error；已挂载时视为"换装"继续执行。
     *  掉落在外的旧实体不回收（重新生成语义，现场遗留）。 */
    static bool MountOneSlot(APawn* Pawn, const FName& SlotName, const FString& SocketName,
                             UStaticMesh* NewMesh, const FTransform& RelativeTransform, FString& Error);

    /** 拼装挂载状态 JSON（与 getPayloadStatus 契约一致）：
     *  {"vehicle":"..","slots":[{"name":"..","mounted":..,"asset":"..","mass":..,"dropped":..}]}
     *  Pawn 为空时输出空 slots 数组。 */
    static void BuildSlotStatusJson(const APawn* Pawn, const FString& VehicleName, std::string& OutJson);
};
