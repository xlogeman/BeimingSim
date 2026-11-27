#pragma once

#include "CoreMinimal.h"

class AWalkerNPC;
class UWorld;

/**
 * 巡逻路径策略：NavMesh 可用性探测、目标点吸附、随机可达点生成。
 * 只依赖 World 与 NPC 的只读配置，不包含巡逻状态机；由 AWalkerAIController 按需构造。
 */
class FWalkerPatrolPathProvider
{
public:
	FWalkerPatrolPathProvider(UWorld* InWorld, AWalkerNPC* InNPC) : World(InWorld), NPC(InNPC) {}

	bool DetectNavMesh() const;
	FVector ClampToNavMesh(const FVector& Point) const;
	FVector PickRandomPoint(const FVector& Home, float Radius) const;

private:
	UWorld* World = nullptr;
	AWalkerNPC* NPC = nullptr;
};
