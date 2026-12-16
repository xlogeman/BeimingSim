#include "Config/Data/SimCameraCaptureCodec.h"

#include "Config/Data/SimSettingsRepository.h"

namespace SimCameraCaptureCodec
{
    static void FindCaptureValues(const TSharedPtr<FJsonObject>& Section, bool bSceneOnly,
        double& FovValue, double& WidthValue, double& HeightValue,
        bool& bFoundFov, bool& bFoundWidth, bool& bFoundHeight)
    {
        const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
        TSharedPtr<FJsonValue> Field = Section->TryGetField(TEXT("CaptureSettings"));
        if (Field.IsValid() && Field->TryGetArray(Arr) && Arr)
        {
            for (const TSharedPtr<FJsonValue>& Elem : *Arr)
            {
                if (const TSharedPtr<FJsonObject> Obj = FSimSettingsRepository::AsJsonObject(Elem))
                {
                    double ImageType = -1;
                    Obj->TryGetNumberField(TEXT("ImageType"), ImageType);
                    if (bSceneOnly && ImageType != 0)
                    {
                        continue;
                    }
                    double Num = 0;
                    if (Obj->TryGetNumberField(TEXT("FOV_Degrees"), Num))
                    {
                        FovValue = Num;
                        bFoundFov = true;
                    }
                    if (Obj->TryGetNumberField(TEXT("Width"), Num))
                    {
                        WidthValue = Num;
                        bFoundWidth = true;
                    }
                    if (Obj->TryGetNumberField(TEXT("Height"), Num))
                    {
                        HeightValue = Num;
                        bFoundHeight = true;
                    }
                }
            }
        }
    }

    void InjectPseudoParams(const TSharedPtr<FJsonObject>& CameraObj, const TSharedPtr<FJsonObject>& Root,
        TArray<FSimSettingParam>& InOutParams)
    {
        double FovValue = 90.0;
        double WidthValue = 256.0;
        double HeightValue = 144.0;
        bool bFoundFov = false;
        bool bFoundWidth = false;
        bool bFoundHeight = false;
        FindCaptureValues(CameraObj, true, FovValue, WidthValue, HeightValue, bFoundFov, bFoundWidth, bFoundHeight);
        if (!bFoundFov || !bFoundWidth || !bFoundHeight)
        {
            FindCaptureValues(CameraObj, false, FovValue, WidthValue, HeightValue, bFoundFov, bFoundWidth, bFoundHeight);
        }
        if (!bFoundFov || !bFoundWidth || !bFoundHeight)
        {
            if (const TSharedPtr<FJsonObject> Defaults = FSimSettingsRepository::NavigateObject(Root, { TEXT("CameraDefaults") }))
            {
                FindCaptureValues(Defaults, true, FovValue, WidthValue, HeightValue, bFoundFov, bFoundWidth, bFoundHeight);
            }
        }
        const int32 InsertIndex = (InOutParams.Num() > 0 && InOutParams[0].Key == TEXT("Enabled")) ? 1 : 0;
        InOutParams.Insert({ TEXT("FOV_Degrees"), FString::Printf(TEXT("%.1f"), FovValue), 1 }, InsertIndex);
        InOutParams.Insert({ TEXT("Width"), FString::FromInt(static_cast<int32>(WidthValue)), 1 }, InsertIndex + 1);
        InOutParams.Insert({ TEXT("Height"), FString::FromInt(static_cast<int32>(HeightValue)), 1 }, InsertIndex + 2);
    }

    void SplitParams(bool bCamera, const TArray<FSimSettingParam>& Params,
        TArray<FSimSettingParam>& OutRemaining, TMap<FString, double>& OutCaptureValues)
    {
        for (const FSimSettingParam& Param : Params)
        {
            if (bCamera && Param.Type != 3 &&
                (Param.Key == TEXT("FOV_Degrees") || Param.Key == TEXT("Width") || Param.Key == TEXT("Height")))
            {
                OutCaptureValues.Add(Param.Key, FCString::Atod(*Param.RawValue));
                continue;
            }
            OutRemaining.Add(Param);
        }
    }

    void ApplyCaptureValues(const TMap<FString, double>& CaptureValues, FJsonObject& CameraObj)
    {
        const TArray<TSharedPtr<FJsonValue>>* CaptureArray = nullptr;
        TSharedPtr<FJsonValue> CaptureField = CameraObj.TryGetField(TEXT("CaptureSettings"));
        if (CaptureField.IsValid() && CaptureField->TryGetArray(CaptureArray) && CaptureArray && CaptureArray->Num() > 0)
        {
            for (const TSharedPtr<FJsonValue>& Elem : *CaptureArray)
            {
                if (const TSharedPtr<FJsonObject> CaptureObj = FSimSettingsRepository::AsJsonObject(Elem))
                {
                    for (const auto& Pair : CaptureValues)
                    {
                        CaptureObj->SetNumberField(Pair.Key, Pair.Value);
                    }
                }
            }
        }
        else
        {
            const TSharedPtr<FJsonObject> SceneCapture = MakeShared<FJsonObject>();
            SceneCapture->SetNumberField(TEXT("ImageType"), 0);
            for (const auto& Pair : CaptureValues)
            {
                SceneCapture->SetNumberField(Pair.Key, Pair.Value);
            }
            CameraObj.SetArrayField(TEXT("CaptureSettings"),
                { MakeShared<FJsonValueObject>(SceneCapture) });
        }
    }
}
