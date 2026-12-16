#include "Switch/UI/ControlSwitchStyle.h"

#include "Engine/Texture2D.h"

namespace ControlSwitchStyle
{
    constexpr int32 GearTextureSize = 64;         // 纹理分辨率（缩小显示获得更平滑边缘）

    UTexture2D* GetGearIconTexture()
    {
        // 缓存必须用 TWeakObjectPtr：裸 static 指针不阻止 GC，PIE 重启后旧纹理已被
        // 回收，裸指针 IsValid() 会对失效对象槽位做 IndexToObject 导致断言崩溃
        static TWeakObjectPtr<UTexture2D> GearTex;
        if (UTexture2D* Cached = GearTex.Get())
        {
            return Cached;
        }
        UTexture2D* NewTex = UTexture2D::CreateTransient(GearTextureSize, GearTextureSize, PF_B8G8R8A8);
        if (!NewTex)
        {
            return nullptr;
        }
        GearTex = NewTex;
        NewTex->SRGB = true;
        NewTex->NeverStream = true;

        FTexturePlatformData* PlatformData = NewTex->GetPlatformData();
        if (!PlatformData || PlatformData->Mips.Num() == 0)
        {
            GearTex = nullptr;
            return nullptr;
        }
        constexpr float Teeth = 8.f;
        constexpr float BodyR = 0.56f;
        constexpr float ToothH = 0.22f;
        constexpr float HoleR = 0.22f;
        const float Half = GearTextureSize * 0.5f;
        const float AA = 2.f / Half;

        uint8* MipData = static_cast<uint8*>(PlatformData->Mips[0].BulkData.Lock(LOCK_READ_WRITE));
        for (int32 y = 0; y < GearTextureSize; ++y)
        {
            for (int32 x = 0; x < GearTextureSize; ++x)
            {
                const float U = (x + 0.5f - Half) / Half;
                const float V = (y + 0.5f - Half) / Half;
                const float R = FMath::Sqrt(U * U + V * V);
                const float Ang = FMath::Atan2(V, U);
                const float Tooth = FMath::SmoothStep(0.f, 0.5f, FMath::Sin(Teeth * Ang));
                float Alpha = FMath::Clamp((BodyR + ToothH * Tooth - R) / AA * 0.5f + 0.5f, 0.f, 1.f);
                Alpha *= FMath::Clamp((R - HoleR) / AA * 0.5f + 0.5f, 0.f, 1.f);

                uint8* Px = MipData + (static_cast<int64>(y) * GearTextureSize + x) * 4;
                Px[0] = 255;
                Px[1] = 255;
                Px[2] = 255;
                Px[3] = static_cast<uint8>(Alpha * 255.f);
            }
        }
        PlatformData->Mips[0].BulkData.Unlock();
        NewTex->UpdateResource();
        return NewTex;
    }

}
