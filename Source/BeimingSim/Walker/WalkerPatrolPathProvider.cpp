#include "WalkerPatrolPathProvider.h"

#include "Walker/WalkerNPC.h"
#include "NavigationSystem.h"

bool FWalkerPatrolPathProvider::DetectNavMesh() const
{
	const UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (!NavSys || !NPC)
	{
		return false;
	}

	// 依次尝试 NPC 当前位置与两个巡逻点，任一投影成功即认为导航可用
	FNavLocation Projected;
	const FVector TestPoints[3] = {
		NPC->GetActorLocation(),
		NPC->GetPatrolPointLocation(0),
		NPC->GetPatrolPointLocation(1)
	};

	for (const FVector& Point : TestPoints)
	{
		if (NavSys->ProjectPointToNavigation(Point, Projected, FVector(500.0f, 500.0f, 1000.0f)))
		{
			return true;
		}
	}
	return false;
}

FVector FWalkerPatrolPathProvider::ClampToNavMesh(const FVector& Point) const
{
	const UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (!NavSys)
	{
		return Point;
	}

	// 在附近 10 米范围内寻找导航网格上的最近点
	FNavLocation Projected;
	if (NavSys->ProjectPointToNavigation(Point, Projected, FVector(1000.0f, 1000.0f, 1000.0f)))
	{
		return Projected.Location;
	}
	return Point;
}

FVector FWalkerPatrolPathProvider::PickRandomPoint(const FVector& Home, float Radius) const
{
	// 有导航网格：取半径内随机可达点（保证走得过去）
	const UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (NavSys)
	{
		FNavLocation RandomPoint;
		if (NavSys->GetRandomReachablePointInRadius(Home, Radius, RandomPoint))
		{
			return RandomPoint.Location;
		}
	}

	// 没有导航网格：在半径内随机取一个平面点
	const float Angle = FMath::FRandRange(0.0f, 2.0f * PI);
	const float Dist = FMath::Sqrt(FMath::FRandRange(0.0f, 1.0f)) * Radius;
	return Home + FVector(FMath::Cos(Angle) * Dist, FMath::Sin(Angle) * Dist, 0.0f);
}
