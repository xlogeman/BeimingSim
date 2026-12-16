#include "Character/UI/InventoryStyle.h"

#include "Engine/Texture2D.h"

namespace InventoryStyle
{
    constexpr int32 IconTextureSize = 64;     // 纹理分辨率（缩小显示获得更平滑边缘）

    UTexture2D* GetBagIconTexture()
    {
        // 缓存策略与齿轮图标一致：弱引用缓存防 PIE 重启后 GC 失效
        static TWeakObjectPtr<UTexture2D> BagTex;
        if (UTexture2D* Cached = BagTex.Get())
        {
            return Cached;
        }
        UTexture2D* NewTex = UTexture2D::CreateTransient(IconTextureSize, IconTextureSize, PF_B8G8R8A8);
        if (!NewTex)
        {
            return nullptr;
        }
        BagTex = NewTex;
        NewTex->SRGB = true;
        NewTex->NeverStream = true;

        FTexturePlatformData* PlatformData = NewTex->GetPlatformData();
        if (!PlatformData || PlatformData->Mips.Num() == 0)
        {
            BagTex = nullptr;
            return nullptr;
        }

        // 背包轮廓（单位化坐标，(0,0) 为纹理中心）：主体圆角矩形 + 顶部提手圆环
        const FVector2D BodyHalf(0.36f, 0.26f);   // 主体半宽/半高
        const FVector2D BodyCenter(0.f, 0.10f);   // 主体中心偏下
        constexpr float BodyCorner = 0.12f;       // 主体圆角
        const FVector2D HandleCenter(0.f, -0.13f);
        constexpr float HandleRX = 0.18f;         // 提手椭圆环半径
        constexpr float HandleRY = 0.17f;
        constexpr float HandleRing = 0.05f;       // 提手环厚
        const float Half = IconTextureSize * 0.5f;
        const float AA = 2.f / Half;

        auto RoundedBoxSDF = [](const FVector2D& P, const FVector2D& Center, const FVector2D& HalfSize,
            float Corner) -> float
        {
            const FVector2D Q(FMath::Abs(P.X - Center.X) - (HalfSize.X - Corner),
                FMath::Abs(P.Y - Center.Y) - (HalfSize.Y - Corner));
            const float Outside = FMath::Sqrt(FMath::Max(Q.X, 0.f) * FMath::Max(Q.X, 0.f) +
                FMath::Max(Q.Y, 0.f) * FMath::Max(Q.Y, 0.f));
            const float Inside = FMath::Min(FMath::Max(Q.X, Q.Y), 0.f);
            return Outside + Inside - Corner;
        };
        auto EllipseSDF = [](const FVector2D& P, const FVector2D& Center, float RX, float RY) -> float
        {
            const FVector2D Q((P.X - Center.X) / RX, (P.Y - Center.Y) / RY);
            return (FMath::Sqrt(Q.X * Q.X + Q.Y * Q.Y) - 1.f) * FMath::Min(RX, RY);
        };

        uint8* MipData = static_cast<uint8*>(PlatformData->Mips[0].BulkData.Lock(LOCK_READ_WRITE));
        for (int32 y = 0; y < IconTextureSize; ++y)
        {
            for (int32 x = 0; x < IconTextureSize; ++x)
            {
                const FVector2D P((x + 0.5f - Half) / Half, (y + 0.5f - Half) / Half);

                float Alpha = FMath::Clamp(-RoundedBoxSDF(P, BodyCenter, BodyHalf, BodyCorner) / AA
                    * 0.5f + 0.5f, 0.f, 1.f);

                // 提手：椭圆环，仅保留主体上缘以上部分
                float Ring = FMath::Abs(EllipseSDF(P, HandleCenter, HandleRX, HandleRY)) - HandleRing;
                float HandleAlpha = FMath::Clamp(-Ring / AA * 0.5f + 0.5f, 0.f, 1.f);
                // 提手只保留主体上缘以上（过渡带宽 AA，避免锯齿硬边）
                const float BodyTop = BodyCenter.Y - BodyHalf.Y + 0.02f;
                HandleAlpha *= FMath::Clamp((BodyTop - P.Y) / AA * 0.5f + 0.5f, 0.f, 1.f);
                Alpha = FMath::Max(Alpha, HandleAlpha);

                uint8* Px = MipData + (static_cast<int64>(y) * IconTextureSize + x) * 4;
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
