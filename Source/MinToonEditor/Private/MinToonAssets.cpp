#include "MinToonAssets.h"
#include "MinToonLibrary.h"

#include "Editor.h"
#include "Engine/Texture2D.h"
#include "Engine/ToonProfile.h"
#include "Factories/MaterialFactoryNew.h"
#include "Factories/MaterialInstanceConstantFactoryNew.h"
#include "IAssetTools.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionCameraPositionWS.h"
#include "Materials/MaterialExpressionClamp.h"
#include "Materials/MaterialExpressionDistance.h"
#include "Materials/MaterialExpressionDivide.h"
#include "Materials/MaterialExpressionFresnel.h"
#include "Materials/MaterialExpressionLinearInterpolate.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionNormalize.h"
#include "Materials/MaterialExpressionObjectPositionWS.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionSubstrate.h"
#include "Materials/MaterialExpressionSubtract.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionTwoSidedSign.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Subsystems/EditorAssetSubsystem.h"

namespace MinToon
{
using MEL = UMaterialEditingLibrary;
using MIC = UMaterialInstanceConstant;

struct FPart
{
    FString Name;
    FLinearColor Shadow;
    float ShadowEnd, LightStart;
    float HighlightStart, HighlightEnd, Highlight;
    float DiffuseIndirect, SpecularIndirect;
    float Roughness, Specular, Rim, Width, FromPivot;
};

// Half-Lambert ramp inputs include the shadow factor. A single step avoids bands at shadow edges.
const FPart Parts[] = {
    {TEXT("Body"), {0.62f,0.50f,0.55f}, 0.42f,0.47f, 0.92f,0.94f,0.6f, 1.f,0.15f, 0.6f,0.25f,0.20f,0.25f,0.f},
    {TEXT("Face"), {0.84f,0.70f,0.70f}, 0.18f,0.24f, 0.f,1.f,0.f, 1.f,0.10f, 0.8f,0.10f,0.10f,0.15f,0.f},
    {TEXT("Hair"), {0.55f,0.47f,0.58f}, 0.40f,0.45f, 0.78f,0.80f,1.f, 1.f,0.20f, 0.35f,0.50f,0.25f,0.25f,0.f},
    {TEXT("Background"), {0.50f,0.55f,0.68f}, 0.40f,0.46f, 0.f,1.f,0.f, 1.8f,0.20f, 0.8f,0.10f,0.f,0.8f,1.f}
};

void SetRamp(FRichCurve& Curve, float Low, float High, float Start, float End)
{
    Curve.Reset();
    Curve.AddKey(0.f, Low);
    if (Start > 0.f) Curve.AddKey(Start, Low);
    if (End < 1.f) Curve.AddKey(End, High);
    Curve.AddKey(1.f, High);
}

UToonProfile* CreateProfile(const FString& Folder, const FString& Name, const FMinToonSettings& Settings,
                            const FPart* Part = nullptr)
{
    UToonProfile* Profile = Cast<UToonProfile>(IAssetTools::Get().CreateAsset(
        Name, Folder, UToonProfile::StaticClass(), nullptr));
    if (!Profile) return nullptr;
    Profile->Guid = FGuid::NewGuid();
    FToonProfileStruct& Style = Profile->Settings;
    Style.DiffuseIndirectScale = Settings.DiffuseIndirectScale;
    Style.SpecularIndirectScale = Settings.SpecularIndirectScale;
    if (Part)
    {
        Style.bDiffuseRampIncludeShadow = true;
        for (int32 I = 0; I < 3; ++I)
        {
            SetRamp(Style.DiffuseRamp.ColorCurves[I], Part->Shadow.Component(I), 1.f, Part->ShadowEnd, Part->LightStart);
            SetRamp(Style.SpecularRamp.ColorCurves[I], 0.f, Part->Highlight, Part->HighlightStart, Part->HighlightEnd);
        }
    }
    Profile->PostEditChange();
    return Profile;
}

struct FGraph
{
    UMaterial* Material;

    template<typename T>
    T* Node(int32 X, int32 Y)
    {
        return CastChecked<T>(MEL::CreateMaterialExpression(Material, T::StaticClass(), X, Y));
    }

    template<typename T>
    T* Binary(int32 X, int32 Y, UMaterialExpression* A, UMaterialExpression* B)
    {
        T* Op = Node<T>(X, Y);
        Op->A.Connect(0, A);
        Op->B.Connect(0, B);
        return Op;
    }

    UMaterialExpression* Scalar(FName Name, float Value, int32 X, int32 Y, float Min=0.f, float Max=1.f)
    {
        auto* Param = Node<UMaterialExpressionScalarParameter>(X, Y);
        Param->ParameterName = Name;
        Param->Group = "MinToon";
        Param->DefaultValue = Value;
        Param->SliderMin = Min;
        Param->SliderMax = Max;
        return Param;
    }

    UMaterialExpression* Color(FName Name, FLinearColor Value, int32 X, int32 Y)
    {
        auto* Param = Node<UMaterialExpressionVectorParameter>(X, Y);
        Param->ParameterName = Name;
        Param->Group = "MinToon";
        Param->DefaultValue = Value;
        return Param;
    }

    UMaterialExpression* Albedo(int32 X, int32 Y)
    {
        auto* Texture = Node<UMaterialExpressionTextureSampleParameter2D>(X,Y);
        Texture->ParameterName = "BaseColorTexture";
        Texture->Group = "MinToon";
        Texture->Texture = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
        return Texture;
    }

    bool Toon(UToonProfile* Profile, const FMinToonSettings& S, float RimStrength)
    {
        auto* BSDF = Node<UMaterialExpressionSubstrateToonBSDF>(-150,0);
        auto* Parameter = Node<UMaterialExpressionSubstrateToonProfileParameter>(-500,800);
        Parameter->ParameterName = "ToonProfile";
        Parameter->Group = "MinToon";
        Parameter->ToonProfile = Profile;
        BSDF->ToonProfile.Connect(0, Parameter);

        auto* Texture = Albedo(-900,-320);
        auto* Tint = Color("BaseColor", S.BaseColor, -900,-120);
        BSDF->BaseColor.Connect(0, Binary<UMaterialExpressionMultiply>(-500,-220, Texture, Tint));
        BSDF->Roughness.Connect(0, Scalar("Roughness", S.Roughness, -500,0));
        BSDF->Specular.Connect(0, Scalar("Specular", S.Specular, -500,120));
        BSDF->Anisotropy.Connect(0, Scalar("Anisotropy", S.Anisotropy, -500,240,-1.f));

        auto* Fresnel = Node<UMaterialExpressionFresnel>(-900,380);
        Fresnel->BaseReflectFraction = 0.f;
        Fresnel->ExponentIn.Connect(0, Scalar("RimPower", 4.f, -1200,380,0.5f,10.f));
        auto* Rim = Binary<UMaterialExpressionMultiply>(-700,380,Fresnel, Color("RimColor",{1.f,0.95f,0.9f},-900,520));
        auto* Scaled = Binary<UMaterialExpressionMultiply>(-500,420,Rim, Scalar("RimStrength",RimStrength,-700,560));
        BSDF->EmissiveColor.Connect(0, Binary<UMaterialExpressionAdd>(-300,460,Scaled,
            Color("EmissiveColor", FLinearColor::Black, -500,600)));
        return MEL::ConnectMaterialProperty(BSDF, TEXT(""), MP_FrontMaterial)
            && MEL::ConnectMaterialProperty(Texture, TEXT("A"), MP_OpacityMask);
    }

    bool Outline()
    {
        Material->TwoSided = true;
        Material->BlendMode = BLEND_Masked;
        auto* Unlit = Node<UMaterialExpressionSubstrateUnlitBSDF>(-150,0);
        Unlit->EmissiveColor.Connect(0, Color("OutlineColor",{0.06f,0.045f,0.05f},-500,0));

        // Keep only back faces and cut away the same texels as the original masked surface.
        auto* Flip = Node<UMaterialExpressionMultiply>(-700,200);
        Flip->A.Connect(0, Node<UMaterialExpressionTwoSidedSign>(-900,200));
        Flip->ConstB = -0.5f;
        auto* Back = Node<UMaterialExpressionAdd>(-500,200);
        Back->A.Connect(0, Flip);
        Back->ConstB = 0.5f;
        auto* Mask = Node<UMaterialExpressionMultiply>(-350,200);
        Mask->B.Connect(0, Back);
        if (!MEL::ConnectMaterialExpressions(Albedo(-900,0), TEXT("A"), Mask, TEXT("A"))) return false;

        // The pivot direction closes split edges on convex props. Characters follow vertex normals.
        auto* Position = Node<UMaterialExpressionWorldPosition>(-1500,500);
        Position->WorldPositionShaderOffset = WPT_ExcludeAllShaderOffsets;
        auto* Pivot = Node<UMaterialExpressionObjectPositionWS>(-1500,620);
        auto* Radial = Node<UMaterialExpressionNormalize>(-1150,560);
        Radial->VectorInput.Connect(0, Binary<UMaterialExpressionSubtract>(-1300,560,Position,Pivot));
        auto* Direction = Node<UMaterialExpressionLinearInterpolate>(-950,450);
        Direction->A.Connect(0, Node<UMaterialExpressionVertexNormalWS>(-1150,420));
        Direction->B.Connect(0, Radial);
        Direction->Alpha.Connect(0, Scalar("OutlineFromPivot",0.f,-1150,700));

        auto* Camera = Node<UMaterialExpressionCameraPositionWS>(-1500,800);
        auto* Distance = Binary<UMaterialExpressionDistance>(-1300,800,Position,Camera);
        auto* Scale = Node<UMaterialExpressionClamp>(-950,800);
        Scale->Input.Connect(0, Binary<UMaterialExpressionDivide>(-1150,800,Distance,
            Scalar("OutlineReferenceDistance",500.f,-1300,920,50.f,5000.f)));
        Scale->MinDefault = 0.5f;
        Scale->MaxDefault = 4.f;

        // Push the hull behind layered geometry such as the mouth and jaw.
        auto* TowardCamera = Node<UMaterialExpressionNormalize>(-950,1000);
        TowardCamera->VectorInput.Connect(0, Binary<UMaterialExpressionSubtract>(-1150,1000,Camera,Position));
        auto* Bias = Binary<UMaterialExpressionMultiply>(-750,1000,TowardCamera,
            Scalar("OutlineDepthBias",1.f,-950,1100,0.f,10.f));
        auto* Width = Binary<UMaterialExpressionMultiply>(-750,500,Direction, Scalar("OutlineWidth",0.2f,-950,650,0.f,5.f));
        auto* Offset = Binary<UMaterialExpressionSubtract>(-650,600,Width,Bias);
        auto* WPO = Binary<UMaterialExpressionMultiply>(-500,600,Offset,Scale);
        return MEL::ConnectMaterialProperty(Unlit, TEXT(""), MP_FrontMaterial)
            && MEL::ConnectMaterialProperty(Mask, TEXT(""), MP_OpacityMask)
            && MEL::ConnectMaterialProperty(WPO, TEXT(""), MP_WorldPositionOffset);
    }
};

UMaterial* CreateMaterial(const FString& Folder, const FString& Name, FString& Error,
                          UToonProfile* Profile = nullptr, const FMinToonSettings& Settings = {}, float Rim = 0.f)
{
    UMaterial* Material = Cast<UMaterial>(IAssetTools::Get().CreateAsset(
        Name, Folder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
    if (!Material)
    {
        Error = TEXT("Could not create ") + Name;
        return nullptr;
    }
    Material->SetUsageByFlag(MATUSAGE_SkeletalMesh, true);
    Material->SetUsageByFlag(MATUSAGE_MorphTargets, true);
    FGraph Graph{Material};
    if (!(Profile ? Graph.Toon(Profile, Settings, Rim) : Graph.Outline()))
    {
        Error = TEXT("Could not connect material outputs on ") + Name;
        return nullptr;
    }
    const TArray<FString> Errors = MEL::RecompileMaterial(Material);
    if (!Errors.IsEmpty())
    {
        Error = Name + TEXT(": ") + FString::Join(Errors, TEXT("\n"));
        return nullptr;
    }
    return Material;
}

bool ValidRoot(const FString& Root)
{
    if (!Root.StartsWith(TEXT("/Game/"), ESearchCase::CaseSensitive) || Root.EndsWith(TEXT("/")) || Root.Contains(TEXT("//")))
        return false;
    for (TCHAR C : Root)
    {
        if (!(C < 128 && (FChar::IsAlnum(C) || C == '/' || C == '_'))) return false;
    }
    return true;
}

bool ValidSettings(const FMinToonSettings& S)
{
    const auto Unit = [](float X){ return X >= 0.f && X <= 1.f; };
    return Unit(S.BaseColor.R) && Unit(S.BaseColor.G) && Unit(S.BaseColor.B)
        && Unit(S.Roughness) && Unit(S.Specular) && Unit(FMath::Abs(S.Anisotropy))
        && S.DiffuseIndirectScale >= 0.f && FMath::IsFinite(S.DiffuseIndirectScale)
        && S.SpecularIndirectScale >= 0.f && FMath::IsFinite(S.SpecularIndirectScale);
}

MIC* CreateInstance(const FString& Folder, const FString& Name, UMaterialInterface* Parent)
{
    MIC* Instance = Cast<MIC>(IAssetTools::Get().CreateAsset(
        Name, Folder, MIC::StaticClass(), NewObject<UMaterialInstanceConstantFactoryNew>()));
    if (Instance) MEL::SetMaterialInstanceParent(Instance, Parent);
    return Instance;
}

bool Save(const TArray<UObject*>& Assets, FString& Error)
{
    auto* EditorAssets = GEditor->GetEditorSubsystem<UEditorAssetSubsystem>();
    for (UObject* Asset : Assets)
    {
        if (!EditorAssets->SaveLoadedAsset(Asset, false))
        {
            Error = TEXT("Could not save ") + Asset->GetPathName();
            return false;
        }
    }
    return true;
}
}

using namespace MinToon;

FString UMinToonLibrary::CheckRenderer()
{
    const auto* Substrate = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Substrate"));
    const auto* Format = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Substrate.ProjectGBufferFormat"));
    if (!Substrate || Substrate->GetInt() != 1) return TEXT("Enable Substrate in Project Settings > Rendering and restart.");
    if (!Format || Format->GetInt() != 0) return TEXT("Select Blendable GBuffer in Project Settings > Rendering and restart.");
    return {};
}

TArray<UObject*> UMinToonLibrary::CreateStarterAssets(const FString& Root, const FMinToonSettings& Settings, FString& Error)
{
    Error = CheckRenderer();
    if (!ValidRoot(Root) || !ValidSettings(Settings)) Error = TEXT("Invalid MinToon asset folder or material settings.");
    if (!Error.IsEmpty()) return {};
    auto* EditorAssets = GEditor->GetEditorSubsystem<UEditorAssetSubsystem>();
    for (const TCHAR* Name : {TEXT("TP_MinToon"), TEXT("M_MinToon"), TEXT("MI_MinToon")})
    {
        if (EditorAssets->DoesAssetExist(Root / Name))
        {
            Error = TEXT("MinToon will not overwrite ") + (Root / Name);
            return {};
        }
    }
    auto* Profile = CreateProfile(Root, TEXT("TP_MinToon"), Settings);
    if (!Profile) { Error = TEXT("Cannot create starter profile."); return {}; }
    auto* Material = CreateMaterial(Root, TEXT("M_MinToon"), Error, Profile, Settings);
    if (!Material) return {};
    auto* Instance = CreateInstance(Root, TEXT("MI_MinToon"), Material);
    if (!Instance) { Error = TEXT("Cannot create starter instance."); return {}; }
    MEL::UpdateMaterialInstance(Instance);
    TArray<UObject*> Assets{Profile, Material, Instance};
    if (!Save(Assets, Error)) return {};
    return Assets;
}

TMap<FString, UObject*> UMinToonLibrary::EnsureStyleLibrary(const FString& Root, FString& Error)
{
    Error = CheckRenderer();
    if (!ValidRoot(Root)) Error = TEXT("Use a folder under /Game, with only ASCII letters, digits and underscores.");
    if (!Error.IsEmpty()) return {};
    TMap<FString, FString> Names;
    Names.Add(TEXT("Outline"), TEXT("M_MinToon_Outline"));
    for (const FPart& Part : Parts)
    {
        Names.Add(TEXT("TP_") + Part.Name, TEXT("TP_MinToon_") + Part.Name);
        Names.Add(TEXT("M_") + Part.Name, TEXT("M_MinToon_") + Part.Name);
        Names.Add(TEXT("MI_Outline_") + Part.Name, TEXT("MI_MinToon_Outline_") + Part.Name);
    }

    auto* EditorAssets = GEditor->GetEditorSubsystem<UEditorAssetSubsystem>();
    TMap<FString, UObject*> Assets;
    for (const auto& Pair : Names)
    {
        const FString Path = Root / Pair.Value;
        if (!EditorAssets->DoesAssetExist(Path)) continue;
        UObject* Asset = EditorAssets->LoadAsset(Path);
        UClass* Type = Pair.Key.StartsWith(TEXT("TP_")) ? UToonProfile::StaticClass()
            : Pair.Key.StartsWith(TEXT("MI_")) ? MIC::StaticClass() : UMaterial::StaticClass();
        if (!Asset || !Asset->IsA(Type)) { Error = TEXT("Invalid MinToon asset at ") + Path; return {}; }
        Assets.Add(Pair.Key, Asset);
    }
    if (Assets.Num() == Names.Num()) return Assets;
    if (!Assets.IsEmpty()) { Error = TEXT("Incomplete style library at ") + Root; return {}; }

    UMaterial* Outline = CreateMaterial(Root, Names[TEXT("Outline")], Error);
    if (!Outline) return {};
    Assets.Add(TEXT("Outline"), Outline);
    for (const FPart& Part : Parts)
    {
        const FString TP = TEXT("TP_") + Part.Name;
        const FString M = TEXT("M_") + Part.Name;
        const FString MI = TEXT("MI_Outline_") + Part.Name;
        FMinToonSettings Settings;
        Settings.BaseColor = FLinearColor::White;
        Settings.Roughness = Part.Roughness;
        Settings.Specular = Part.Specular;
        Settings.DiffuseIndirectScale = Part.DiffuseIndirect;
        Settings.SpecularIndirectScale = Part.SpecularIndirect;
        auto* Profile = CreateProfile(Root, Names[TP], Settings, &Part);
        if (!Profile) { Error = TEXT("Cannot create ") + Names[TP]; return {}; }
        auto* Parent = CreateMaterial(Root, Names[M], Error, Profile, Settings, Part.Rim);
        if (!Parent) return {};
        auto* Instance = CreateInstance(Root, Names[MI], Outline);
        if (!Instance) { Error = TEXT("Cannot create ") + Names[MI]; return {}; }
        MEL::SetMaterialInstanceScalarParameterValue(Instance, "OutlineWidth", Part.Width);
        MEL::SetMaterialInstanceScalarParameterValue(Instance, "OutlineFromPivot", Part.FromPivot);
        MEL::UpdateMaterialInstance(Instance);
        Assets.Add(TP, Profile);
        Assets.Add(M, Parent);
        Assets.Add(MI, Instance);
    }
    TArray<UObject*> Created;
    Assets.GenerateValueArray(Created);
    if (!Save(Created, Error)) return {};
    return Assets;
}
