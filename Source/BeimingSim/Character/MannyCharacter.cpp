#include "MannyCharacter.h"

#include "UObject/SoftObjectPath.h"

AMannyCharacter::AMannyCharacter()
{
    // 外观换成第三人称模板 Manny；骨架与 Quinn 一致，动画类沿用基类的 ABP_Unarmed
    MeshAsset = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(
        TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple")));
}
