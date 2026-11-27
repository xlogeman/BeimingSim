// Copyright Epic Games, Inc. All Rights Reserved.

#include "BeimingSim.h"
#include "Modules/ModuleManager.h"

#if WITH_EDITOR
#include "AssetToolsModule.h"
#include "EditorAssetLibrary.h"
#include "Factories/BlendSpaceFactoryNew.h"
#include "Animation/BlendSpace.h"
#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/CoreDelegates.h"
#include "UObject/UnrealType.h"

namespace
{
    const TCHAR* BeastBSAsset = TEXT("/Game/SciFi_Beast06/Animations/BS_BeastLocomotion");
    const TCHAR* BeastMeshAsset = TEXT("/Game/SciFi_Beast06/Mesh/SK_SciFi_Beast06_Skin1.SK_SciFi_Beast06_Skin1");
    const TCHAR* BeastAnimPrefix = TEXT("/Game/SciFi_Beast06/Animations/");

    UAnimSequence* LoadBeastAnim(const TCHAR* Name)
    {
        return LoadObject<UAnimSequence>(nullptr,
            *FString::Printf(TEXT("%s%s.%s"), BeastAnimPrefix, Name, Name));
    }

    // UBlendSpace::BlendParameters 是 protected，运行时/构建时用反射配置轴
    void SetBlendAxis(UBlendSpace* BS, int32 Index, const TCHAR* Name,
        float Min, float Max, int32 GridNum, bool bWrapInput)
    {
        FArrayProperty* ArrayProp = FindFProperty<FArrayProperty>(
            UBlendSpace::StaticClass(), TEXT("BlendParameters"));
        if (!ArrayProp)
        {
            return;
        }
        FScriptArrayHelper Helper(ArrayProp, ArrayProp->ContainerPtrToValuePtr<void>(BS));
        if (!Helper.IsValidIndex(Index))
        {
            return;
        }
        FBlendParameter& Param = *reinterpret_cast<FBlendParameter*>(Helper.GetRawPtr(Index));
        Param.DisplayName = Name;
        Param.Min = Min;
        Param.Max = Max;
        Param.GridNum = GridNum;
        Param.bWrapInput = bWrapInput;
    }

    /**
     * 编辑器首次打开项目时生成科幻兽的 2D 混合空间资产。
     * 必须在编辑器侧做：AddSample / ValidateSampleData / ResampleData 均被
     * #if WITH_EDITOR 保护，打包目标里这些 API 不存在，运行时拼 BlendSpace 会编译失败。
     */
    void EnsureBeastBlendSpace()
    {
        // Cook / 命令行 commandlet 不生成资产：此时资产注册表可能还没扫描完，
        // DoesAssetExist 会误判并触发 CreateAsset 的 unattended Error，导致 Cook 失败。
        // 资产只在用户正常打开编辑器时生成一次。
        if (IsRunningCommandlet())
        {
            return;
        }
        if (UEditorAssetLibrary::DoesAssetExist(BeastBSAsset))
        {
            return;
        }

        USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, BeastMeshAsset);
        UAnimSequence* Idle = LoadBeastAnim(TEXT("Anim_SciFi_Beast06_Idle1"));
        UAnimSequence* WalkF = LoadBeastAnim(TEXT("Anim_SciFi_Beast06_WalkF"));
        UAnimSequence* WalkB = LoadBeastAnim(TEXT("Anim_SciFi_Beast06_WalkB"));
        UAnimSequence* WalkL = LoadBeastAnim(TEXT("Anim_SciFi_Beast06_WalkL"));
        UAnimSequence* WalkR = LoadBeastAnim(TEXT("Anim_SciFi_Beast06_WalkR"));
        UAnimSequence* Run = LoadBeastAnim(TEXT("Anim_SciFi_Beast06_Run"));
        if (!Mesh || !Idle || !WalkF || !WalkB || !WalkL || !WalkR || !Run)
        {
            UE_LOG(LogTemp, Warning, TEXT("SciFiBeast: 混合空间资产生成失败，资源缺失"));
            return;
        }

        UBlendSpaceFactoryNew* Factory = NewObject<UBlendSpaceFactoryNew>();
        Factory->TargetSkeleton = Mesh->GetSkeleton();
        Factory->PreviewSkeletalMesh = Mesh;
        FAssetToolsModule& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools");
        UBlendSpace* BS = Cast<UBlendSpace>(AssetTools.Get().CreateAsset(
            TEXT("BS_BeastLocomotion"), TEXT("/Game/SciFi_Beast06/Animations"),
            UBlendSpace::StaticClass(), Factory));
        if (!BS)
        {
            return;
        }

        const float S = 250.f;   // 与 ABeimingCharacter::WalkSpeed 一致
        const float R = 700.f;   // 与 RunSpeed 一致
        SetBlendAxis(BS, 0, TEXT("Speed"), 0.f, R, 8, false);
        SetBlendAxis(BS, 1, TEXT("Direction"), -180.f, 180.f, 8, true);
        for (int32 Axis = 0; Axis < 2; ++Axis)
        {
            BS->InterpolationParam[Axis].InterpolationTime = 0.15f;
            BS->InterpolationParam[Axis].DampingRatio = 0.7f;
        }

        BS->AddSample(Idle, FVector(0.f, 0.f, 0.f));
        BS->AddSample(WalkF, FVector(S, 0.f, 0.f));
        BS->AddSample(WalkB, FVector(S, 180.f, 0.f));
        BS->AddSample(WalkB, FVector(S, -180.f, 0.f));
        BS->AddSample(WalkL, FVector(S, -90.f, 0.f));
        BS->AddSample(WalkR, FVector(S, 90.f, 0.f));
        // 四个斜向：交错采样点让 45/135 度落在相邻两种步态的过渡区
        BS->AddSample(WalkF, FVector(S, 44.f, 0.f));
        BS->AddSample(WalkR, FVector(S, 46.f, 0.f));
        BS->AddSample(WalkF, FVector(S, -44.f, 0.f));
        BS->AddSample(WalkL, FVector(S, -46.f, 0.f));
        BS->AddSample(WalkB, FVector(S, 136.f, 0.f));
        BS->AddSample(WalkR, FVector(S, 134.f, 0.f));
        BS->AddSample(WalkB, FVector(S, -136.f, 0.f));
        BS->AddSample(WalkL, FVector(S, -134.f, 0.f));
        // 高速：四向 + 四斜向共用同一份 Run
        BS->AddSample(Run, FVector(R, 0.f, 0.f));
        BS->AddSample(Run, FVector(R, 90.f, 0.f));
        BS->AddSample(Run, FVector(R, -90.f, 0.f));
        BS->AddSample(Run, FVector(R, 180.f, 0.f));
        BS->AddSample(Run, FVector(R, -180.f, 0.f));
        BS->AddSample(Run, FVector(R, 45.f, 0.f));
        BS->AddSample(Run, FVector(R, -45.f, 0.f));
        BS->AddSample(Run, FVector(R, 135.f, 0.f));
        BS->AddSample(Run, FVector(R, -135.f, 0.f));

        BS->ValidateSampleData();
        // 关键：不调用 ResampleData 就没有三角剖分，运行时采样为空只剩参考姿势
        BS->ResampleData();
        UEditorAssetLibrary::SaveLoadedAsset(BS);
        UE_LOG(LogTemp, Log, TEXT("SciFiBeast: 已生成混合空间资产 %s"), BeastBSAsset);
    }
}

class FBeimingSimModule : public FDefaultGameModuleImpl
{
public:
    virtual void StartupModule() override
    {
        FCoreDelegates::OnPostEngineInit.AddStatic(&EnsureBeastBlendSpace);
    }
};
#else
class FBeimingSimModule : public FDefaultGameModuleImpl
{
};
#endif

IMPLEMENT_PRIMARY_GAME_MODULE(FBeimingSimModule, BeimingSim, "BeimingSim");
