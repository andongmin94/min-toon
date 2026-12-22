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
#include "Materials/MaterialExpressionCameraVectorWS.h"
#include "Materials/MaterialExpressionLocalPosition.h"
#include "Materials/MaterialExpressionOneMinus.h"
#include "Materials/MaterialExpressionPreSkinnedPosition.h"
#include "Materials/MaterialExpressionVertexInterpolator.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionDepthFade.h"
#include "Materials/MaterialExpressionDivide.h"
#include "Materials/MaterialExpressionEyeAdaptationInverse.h"
#include "Materials/MaterialExpressionSkyAtmosphereLightDirection.h"
#include "Materials/MaterialExpressionTransform.h"
#include "Materials/MaterialExpressionViewProperty.h"
#include "Materials/MaterialExpressionFresnel.h"
#include "Materials/MaterialExpressionLinearInterpolate.h"
#include "Materials/MaterialExpressionMax.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionNormalize.h"
#include "Materials/MaterialExpressionObjectBounds.h"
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
    float DiffuseIndirect, SpecularIndirect, ShadowExtinction;
    float Roughness, Width, FromPivot;
};

// Part-specific diffuse transitions, specular bands and shadow attenuation.
// The parents are matte: Specular, RimStrength and HairBandStrength start at 0, so gloss
// appears only when the source material carries it or the user raises a parameter.
const FPart Parts[] = {
    {TEXT("Body"), {0.61f,0.54f,0.64f}, 0.42f,0.47f, 0.89f,0.94f,0.48f, 0.92f,0.12f,5.f, 0.66f,1.65f,0.f},
    {TEXT("Face"), {0.84f,0.70f,0.70f}, 0.18f,0.24f, 0.f,1.f,0.f, 1.f,0.10f,2.f, 0.8f,1.88f,0.f},
    {TEXT("Hair"), {0.55f,0.47f,0.58f}, 0.40f,0.45f, 0.78f,0.80f,1.f, 1.f,0.20f,6.f, 0.48f,1.75f,0.f},
    {TEXT("Background"), {0.50f,0.55f,0.68f}, 0.40f,0.46f, 0.f,1.f,0.f, 1.f,0.20f,4.f, 0.8f,1.85f,1.f}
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
        Style.ShadowExtinctionCoefficient = Part->ShadowExtinction;
        for (int32 I = 0; I < 3; ++I)
        {
            SetRamp(Style.DiffuseRamp.ColorCurves[I], Part->Shadow.Component(I), 1.f, Part->ShadowEnd, Part->LightStart);
            if (Part->Name == TEXT("Body"))
            {
                // A narrow second shadow under folds, keeping the painted mids intact.
                FRichCurve& Diffuse = Style.DiffuseRamp.ColorCurves[I];
                const float Mid = Part->Shadow.Component(I);
                Diffuse.UpdateOrAddKey(0.f, Mid * 0.72f);
                Diffuse.AddKey(0.17f, Mid * 0.72f);
                Diffuse.AddKey(0.23f, Mid);
            }
            SetRamp(Style.SpecularRamp.ColorCurves[I], 0.f, Part->Highlight, Part->HighlightStart, Part->HighlightEnd);
        }
    }
    Profile->PostEditChange();
    return Profile;
}

enum class EKind : uint8 { Starter, Body, Hair, Iris, IrisGlass, HairGlint, Glass };

struct FGraph
{
    UMaterial* Material;

    static FName ParameterGroup(FName Name)
    {
        const FString Key = Name.ToString();
        if (Key.StartsWith(TEXT("Outline"))) return "Outline";
        if (Key.StartsWith(TEXT("Hair")) || Name == "GlintStrength") return "Hair";
        if (Key.StartsWith(TEXT("Iris")) || Key.StartsWith(TEXT("Catchlight"))) return "Eyes";
        if (Key.StartsWith(TEXT("LipLine"))) return "Lips";
        if (Key.Contains(TEXT("Face"))) return "Face Shadow";
        if (Key.StartsWith(TEXT("MatCap")) || Key.StartsWith(TEXT("Rim"))) return "Reflections";
        if (Name == "Opacity" || Name == "LensClarity" || Name == "ContactFade") return "Transparency";
        return "Surface";
    }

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
        Param->Group = ParameterGroup(Name);
        Param->DefaultValue = Value;
        Param->SliderMin = Min;
        Param->SliderMax = Max;
        return Param;
    }

    UMaterialExpression* Color(FName Name, FLinearColor Value, int32 X, int32 Y)
    {
        auto* Param = Node<UMaterialExpressionVectorParameter>(X, Y);
        Param->ParameterName = Name;
        Param->Group = ParameterGroup(Name);
        Param->DefaultValue = Value;
        return Param;
    }

    UMaterialExpressionTextureSampleParameter2D* Texture2D(FName Name, int32 X, int32 Y,
        UTexture2D* Default = nullptr, EMaterialSamplerType Sampler = SAMPLERTYPE_Color)
    {
        auto* Sample = Node<UMaterialExpressionTextureSampleParameter2D>(X,Y);
        Sample->ParameterName = Name;
        Sample->Group = ParameterGroup(Name);
        Sample->Texture = Default ? Default : LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
        Sample->SamplerType = Sampler;
        return Sample;
    }

    UMaterialExpression* Custom(int32 X, int32 Y, const TCHAR* Label, ECustomMaterialOutputType Type,
                                const TCHAR* Code, std::initializer_list<TPair<FName, UMaterialExpression*>> Inputs)
    {
        auto* Op = Node<UMaterialExpressionCustom>(X, Y);
        Op->Description = Label;
        Op->OutputType = Type;
        Op->Code = Code;
        Op->Inputs.Reset();
        for (const auto& Pair : Inputs)
        {
            FCustomInput& In = Op->Inputs.AddDefaulted_GetRef();
            In.InputName = Pair.Key;
            In.Input.Connect(0, Pair.Value);
        }
        Op->RebuildOutputs();
        return Op;
    }

    UMaterialExpression* SurfaceNormal()
    {
        auto* Flat = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineMaterials/FlatNormal.FlatNormal"));
        return Custom(-1250,850,TEXT("Tangent space normal"),CMOT_Float3,
            TEXT("return normalize(float3(TS.xy * Scale, max(TS.z, 1.e-4)));"),
            {{"TS", Texture2D("NormalTexture",-1600,780,Flat,SAMPLERTYPE_Normal)},
             {"Scale", Scalar("NormalStrength",1.f,-1600,1040,0.f,2.f)}});
    }

    UMaterialExpression* MatCap(UMaterialExpression* Normal, UMaterialExpression* Alpha, UMaterialExpression* Clarity)
    {
        auto* ViewNormal = Node<UMaterialExpressionTransform>(-1000,1100);
        ViewNormal->TransformSourceType = TRANSFORMSOURCE_Tangent;
        ViewNormal->TransformType = TRANSFORM_View;
        ViewNormal->Input.Connect(0, Normal);
        auto* UV = Custom(-800,1100,TEXT("MatCap UV"),CMOT_Float2,
            TEXT("return normalize(Dir).xy * float2(-0.5, 0.5) + 0.5;"), {{"Dir", ViewNormal}});
        auto* Sample = Texture2D("MatCapTexture",-570,1100);
        Sample->Coordinates.Connect(0, UV);
        // Keep the painted reflection stable under auto-exposure. Substrate weights the entire
        // BSDF by coverage, so compensate additive reflections on glass, fading out below 10%.
        auto* Reflection = Node<UMaterialExpressionEyeAdaptationInverse>(-320,1100);
        Reflection->LightValueInput.Connect(0, Sample);
        UMaterialExpression* Strength = Scalar("MatCapStrength",0.f,-570,1380,0.f,4.f);
        if (Alpha)
        {
            Strength = Custom(-320,1360,TEXT("Glass reflection"),CMOT_Float1,
                TEXT("return Gain * (1.0 - 0.86*saturate(ClearLens)) / max(0.1, Coverage);"),
                {{"Gain", Strength}, {"Coverage", Alpha}, {"ClearLens", Clarity}});
        }
        return Binary<UMaterialExpressionMultiply>(-80,1100,Reflection,Strength);
    }

    UMaterialExpression* StableGlow(UMaterialExpression* Input, int32 X, int32 Y)
    {
        auto* Exposure = Node<UMaterialExpressionEyeAdaptationInverse>(X,Y);
        Exposure->LightValueInput.Connect(0, Input);
        return Exposure;
    }

    // A PMX shine layer shares the hair's triangles. The opacity belongs to the light,
    // not to the surface underneath. It must never write an opaque black silhouette.
    bool HairGlint()
    {
        auto* Texture = Texture2D("BaseColorTexture",-950,0);
        auto* Masked = Node<UMaterialExpressionMultiply>(-640,0);
        Masked->A.Connect(0, Texture);
        if (!MEL::ConnectMaterialExpressions(Texture,TEXT("A"),Masked,TEXT("B"))) return false;
        auto* Glow = Binary<UMaterialExpressionMultiply>(-440,0,Masked,Scalar("GlintStrength",0.85f,-660,200,0.f,3.f));
        auto* Unlit = Node<UMaterialExpressionSubstrateUnlitBSDF>(-50,0);
        Unlit->EmissiveColor.Connect(0, StableGlow(Glow,-250,0));
        return MEL::ConnectMaterialProperty(Unlit,TEXT(""),MP_FrontMaterial);
    }

    UMaterialExpression* HairBand(UMaterialExpression* Normal, UMaterialExpression* Base)
    {
        auto* World = Node<UMaterialExpressionTransform>(-1650,1600);
        World->TransformSourceType = TRANSFORMSOURCE_Tangent;
        World->TransformType = TRANSFORM_World;
        World->Input.Connect(0, Normal);
        auto* Shine = Custom(-990,1640,TEXT("Hair highlight"),CMOT_Float3,
            TEXT("float3 n = normalize(Surface);\n")
            TEXT("float3 h = normalize(SunDir + ToView + 1.e-5);\n")
            TEXT("float value = dot(Paint, float3(0.2126,0.7152,0.0722));\n")
            TEXT("float center = clamp(0.08 + h.z*0.55 + Offset, -0.6, 0.9);\n")
            TEXT("float d = abs(n.z - center + 0.055*(value-0.5));\n")
            TEXT("float aa = max(0.018, fwidth(d));\n")
            TEXT("float band = 1.0 - smoothstep(Width-aa, Width+aa, d);\n")
            TEXT("float arc = smoothstep(0.1,0.78,dot(n,h)) * smoothstep(-0.18,0.32,dot(n,SunDir));\n")
            TEXT("return Tint * Gain * arc * band * (0.23 + 0.77*sqrt(saturate(value)));"),
            {{"Surface",World}, {"Paint",Base},
             {"SunDir",Node<UMaterialExpressionSkyAtmosphereLightDirection>(-1650,1750)},
             {"ToView",Node<UMaterialExpressionCameraVectorWS>(-1650,1900)},
             {"Gain",Scalar("HairBandStrength",0.f,-1380,1600,0.f,2.f)},
             {"Width",Scalar("HairBandWidth",0.095f,-1380,1740,0.01f,0.4f)},
             {"Offset",Scalar("HairBandOffset",0.f,-1380,1880,-0.8f,0.8f)},
             {"Tint",Color("HairBandColor",{0.77f,0.84f,1.f},-1380,2020)}});
        return StableGlow(Shine,-720,1640);
    }

    UMaterialExpression* Iris(UMaterialExpression* Base, UMaterialExpression* Map, UMaterialExpression* Amount,
                              UMaterialExpression* Shade, UMaterialExpression*& Catchlight)
    {
        auto* Gain = Custom(-1350,-710,TEXT("Iris coverage"),CMOT_Float1,
            TEXT("return smoothstep(0.18,0.82,Coord.b) * saturate(Amount);"),
            {{"Coord",Map},{"Amount",Amount}});
        auto* Paint = Custom(-1050,-710,TEXT("Iris depth"),CMOT_Float3,
            TEXT("float2 p = Coord.rg * 2.0 - 1.0;\n")
            TEXT("float radius = length(p);\n")
            TEXT("float rim = smoothstep(0.74,1.0,radius);\n")
            TEXT("float upper = smoothstep(0.05,0.76,p.y);\n")
            TEXT("float bounce = smoothstep(0.18,0.74,-p.y) * (1.0-rim);\n")
            TEXT("return Paint * lerp(1.0, (1.0 - 0.46*rim) * (1.0 - 0.44*upper) + 0.33*bounce, saturate(Amount));"),
            {{"Coord",Map},{"Paint",Base},{"Amount",Gain}});
        auto* Spot = Custom(-1050,-1110,TEXT("Eye reflections"),CMOT_Float3,
            TEXT("float2 p = Coord.rg * 2.0 - 1.0;\n")
            TEXT("float d = length((p-Center.xy)*float2(1.0,1.08));\n")
            TEXT("float d2 = length(p + Center.xy*1.32);\n")
            TEXT("float aa = clamp(fwidth(d)*0.62,0.009,0.16);\n")
            TEXT("float reflection = 1.0 - smoothstep(Radius-aa,Radius+aa,d);\n")
            TEXT("reflection += 0.55*(1.0 - smoothstep(Radius*0.42-aa,Radius*0.42+aa,d2));\n")
            TEXT("return reflection * Amount * Brightness * Tint * (1.0 - 0.35*Shade);"),
            {{"Coord",Map},{"Amount",Gain},{"Shade",Shade},{"Center",Color("CatchlightCenter",{-0.33f,0.245f,0.f},-1950,-1280)},
             {"Tint",Color("CatchlightColor",{0.93f,0.99f,1.f},-1650,-1280)},
             {"Brightness",Scalar("CatchlightStrength",2.15f,-1650,-1440,0.f,6.f)},
             {"Radius",Scalar("CatchlightRadius",0.126f,-1650,-1580,0.02f,0.35f)}});
        // Keep the painted iris readable under eyelash and hair shadows. A share
        // of its pigment bypasses direct lighting without adding light twice. The face
        // shadow already tints Base, so it darkens this share as well.
        auto* Fill = Binary<UMaterialExpressionMultiply>(-840,-820,Gain,Scalar("IrisFill",0.65f,-1150,-860));
        auto* Indirect = Binary<UMaterialExpressionMultiply>(-650,-850,Paint,Fill);
        Catchlight = StableGlow(Binary<UMaterialExpressionAdd>(-480,-1060,Spot,Indirect),-290,-1060);
        return Binary<UMaterialExpressionSubtract>(-450,-790,Paint,Indirect);
    }

    UMaterialExpression* FaceShadow(UMaterialExpression* Base, UMaterialExpression* SDF, UMaterialExpression* Detail,
                                    bool bIris, UMaterialExpression*& Shade)
    {
        auto* LocalLight = Node<UMaterialExpressionTransform>(-1550,-560);
        LocalLight->TransformSourceType = TRANSFORMSOURCE_World;
        LocalLight->TransformType = TRANSFORM_Local;
        LocalLight->Input.Connect(0, Node<UMaterialExpressionSkyAtmosphereLightDirection>(-1800,-560));

        auto* Rest = Node<UMaterialExpressionVertexInterpolator>(-1930,-210);
        Rest->Input.Connect(0,Node<UMaterialExpressionPreSkinnedPosition>(-2160,-210));
        auto* Current = Node<UMaterialExpressionLocalPosition>(-1930,-80);
        // Express the light in the undeformed triangle's basis. A rigid head turn now
        // follows the same face map without a runtime component or a second yaw track.
        auto* HeadLight = Custom(-1600,-400,TEXT("Head space light"),CMOT_Float3,
            TEXT("float3 a=ddx(RestPos), b=ddy(RestPos), c=ddx(Pos), d=ddy(Pos);\n")
            TEXT("float3 n=cross(a,b), m=cross(c,d);\n")
            TEXT("if (min(dot(n,n),dot(m,m)) < 1.e-14) return SunDir;\n")
            TEXT("n=normalize(n); m=normalize(m); a=normalize(a); c=normalize(c);\n")
            TEXT("float3 rotated=a*dot(c,SunDir) + cross(n,a)*dot(cross(m,c),SunDir) + n*dot(m,SunDir);\n")
            TEXT("return lerp(SunDir, rotated, saturate(Tracking));"),
            {{"RestPos",Rest},{"Pos",Current},{"SunDir",LocalLight},
             {"Tracking",Scalar("FaceTrackHead",1.f,-1930,40)}});

        // Eyes have their own UVs, so they cannot read the skin's map. Each eye turns as one,
        // at the threshold of the skin around it: one value on the sun's side, one on the other.
        UMaterialExpression* Bounds = Custom(-1330,-1130,TEXT("Eye shadow limits"),CMOT_Float2,
            TEXT("return RestPos.x >= 0.0 ? float2(Near, Far) : float2(Far, Near);"),
            {{"RestPos",Rest},{"Near",Scalar("FaceShadowEyeNear",0.55f,-1550,-1230)},
             {"Far",Scalar("FaceShadowEyeFar",0.37f,-1550,-1130)}});
        if (!bIris)
        {
            Bounds = Custom(-1200,-1000,TEXT("Face shadow limits"),CMOT_Float2,
                // VRM4U imports these packed distance maps as sRGB. Recover their authored RG bytes.
                TEXT("float2 c = saturate(Packed.rg);\n")
                TEXT("float2 rg = lerp(c * 12.92, 1.055 * pow(c, 1.0/2.4) - 0.055, step(0.0031308, c));\n")
                TEXT("float2 skin = lerp(Field.rg, 0.5 + 0.5 * (rg - rg.gr), saturate(UseSource));\n")
                TEXT("float eye = max(EyeSlot, smoothstep(0.18,0.82,Field.b) * Detail);\n")
                TEXT("return lerp(skin, Eye, saturate(eye));"),
                {{"Field",SDF}, {"Packed",Texture2D("SourceFaceSDF",-1550,-1460)}, {"Eye",Bounds}, {"Detail",Detail},
                 {"UseSource",Scalar("UseSourceFaceSDF",0.f,-1550,-1000)},
                 {"EyeSlot",Scalar("FaceShadowEyeSlot",0.f,-1550,-870)}});
        }

        // The incoming sun direction is in mesh space. Facing +Y is yaw 0; yaw is animatable.
        Shade = Custom(-1050,-760,TEXT("Face SDF light threshold"),CMOT_Float1,
            TEXT("float2 axis = float2(sin(radians(Yaw)), cos(radians(Yaw)));\n")
            TEXT("float facing = dot(Sun.xy, axis);\n")
            TEXT("float side = dot(Sun.xy, float2(axis.y, -axis.x));\n")
            TEXT("float angle = atan2(abs(side), facing + 1.e-5) / 3.14159265;\n")
            TEXT("float limit = lerp(Bounds.g, Bounds.r, smoothstep(-0.02, 0.02, side));\n")
            TEXT("float edge = max(0.001, Softness) + min(0.06, fwidth(limit)*0.5);\n")
            TEXT("return saturate(Strength) * smoothstep(limit - edge, limit + edge, angle);"),
            {{"Bounds", Bounds}, {"Sun", HeadLight}, {"Yaw", Scalar("FaceYaw",0.f,-1550,-430,-180.f,180.f)},
             {"Softness", Scalar("FaceShadowSoftness",0.024f,-1550,-300,0.001f,0.25f)},
             {"Strength", Scalar("FaceShadowStrength",0.f,-1550,-170)}});
        auto* Mix = Node<UMaterialExpressionLinearInterpolate>(-700,-700);
        Mix->ConstA = 1.f;
        Mix->B.Connect(0, Color("FaceShadowColor",{0.74f,0.61f,0.66f},-1050,-560));
        Mix->Alpha.Connect(0, Shade);
        auto* Shaded = Binary<UMaterialExpressionMultiply>(-380,-390,Base,Mix);
        if (bIris) return Shaded;
        // Alpha stores the distance from the mesh's lip seam. External maps opt out.
        auto* Seam = Node<UMaterialExpressionOneMinus>(-1270,-1560);
        Seam->Input.Connect(4,SDF);
        return Custom(-380,-880,TEXT("Lip contour"),CMOT_Float3,
            TEXT("return Tint * lerp(float3(1,1,1),Ink,saturate(Stroke * Gain));"),
            {{"Tint",Shaded},{"Stroke",Seam},{"Ink",Color("LipLineColor",{0.255f,0.054f,0.053f},-970,-1560)},
             {"Gain",Scalar("LipLineStrength",0.f,-970,-1280)}});
    }

    bool Toon(UToonProfile* Profile, const FMinToonSettings& S, float RimStrength, UTexture2D* FaceMask, EKind Kind)
    {
        auto* BSDF = Node<UMaterialExpressionSubstrateToonBSDF>(-150,0);
        auto* Parameter = Node<UMaterialExpressionSubstrateToonProfileParameter>(-500,800);
        Parameter->ParameterName = "ToonProfile";
        Parameter->Group = "Surface";
        Parameter->ToonProfile = Profile;
        BSDF->ToonProfile.Connect(0, Parameter);

        auto* Texture = Texture2D("BaseColorTexture",-900,-320);
        auto* Tint = Color("BaseColor", S.BaseColor, -900,-120);
        UMaterialExpression* Base = Binary<UMaterialExpressionMultiply>(-680,-220, Texture, Tint);
        if (Kind != EKind::Starter)
            Base = Binary<UMaterialExpressionMultiply>(-490,-220, Base, Color("StyleTint",FLinearColor::White,-920,-550));
        UMaterialExpression* Accent = nullptr;
        auto* Normal = SurfaceNormal();
        if (FaceMask)
        {
            const bool bIris = Kind == EKind::Iris || Kind == EKind::IrisGlass;
            auto* Field = Texture2D(bIris ? "IrisCoordinates" : "FaceSDF",-1650,-980,FaceMask,SAMPLERTYPE_Masks);
            auto* Amount = Scalar("IrisDefinition",0.f,-1650,-710);
            UMaterialExpression* Shade = nullptr;
            Base = FaceShadow(Base, Field, Amount, bIris, Shade);
            Base = Iris(Base, Field, Amount, Shade, Accent);
        }
        else if (Kind == EKind::Hair) Accent = HairBand(Normal,Base);
        BSDF->BaseColor.Connect(0,Base);
        BSDF->Roughness.Connect(0, Scalar("Roughness", S.Roughness, -500,0));
        BSDF->Specular.Connect(0, Scalar("Specular", S.Specular, -500,120));
        BSDF->Anisotropy.Connect(0, Scalar("Anisotropy", S.Anisotropy, -500,240,-1.f));

        BSDF->Normal.Connect(0, Normal);
        auto* Fresnel = Node<UMaterialExpressionFresnel>(-900,380);
        Fresnel->BaseReflectFraction = 0.f;
        Fresnel->ExponentIn.Connect(0, Scalar("RimPower", 4.f, -1200,380,0.5f,10.f));
        auto* Rim = Binary<UMaterialExpressionMultiply>(-700,380,Fresnel, Color("RimColor",{1.f,0.95f,0.9f},-900,520));
        auto* Scaled = Binary<UMaterialExpressionMultiply>(-500,420,Rim, Scalar("RimStrength",RimStrength,-700,560));
        UMaterialExpression* Glow = Binary<UMaterialExpressionAdd>(-300,460,Scaled,Color("EmissiveColor", FLinearColor::Black, -500,600));
        if (Accent) Glow = Binary<UMaterialExpressionAdd>(-160,940,Glow,Accent);
        UMaterialExpression* Front = BSDF;
        UMaterialExpression* Alpha = nullptr;
        UMaterialExpression* Clarity = nullptr;
        if (Material->BlendMode == BLEND_Translucent)
        {
            auto* SourceAlpha = Node<UMaterialExpressionMultiply>(-480,-850);
            if (!MEL::ConnectMaterialExpressions(Texture, TEXT("A"), SourceAlpha, TEXT("A"))) return false;
            SourceAlpha->B.Connect(0, Scalar("Opacity",1.f,-850,-700));
            Clarity = Scalar("LensClarity",0.f,-850,-570);
            Alpha = Custom(-360,-650,TEXT("Lens coverage"),CMOT_Float1,
                TEXT("return Coverage * (1.0 - 0.8*saturate(ClearLens));"),
                {{"Coverage",SourceAlpha},{"ClearLens",Clarity}});
            // Fade only where translucent skin lies directly on an opaque surface.
            auto* Fade = Node<UMaterialExpressionDepthFade>(-220,-820);
            Fade->InOpacity.Connect(0, Alpha);
            Fade->FadeDistance.Connect(0, Scalar("ContactFade",0.01f,-480,-680,0.0001f,0.5f));
            auto* Coverage = Node<UMaterialExpressionSubstrateWeight>(120,0);
            Coverage->A.Connect(0, BSDF);
            Coverage->Weight.Connect(0, Fade);
            Front = Coverage;
        }
        BSDF->EmissiveColor.Connect(0, Binary<UMaterialExpressionAdd>(-100,700,Glow,MatCap(Normal, Alpha, Clarity)));
        return MEL::ConnectMaterialProperty(Front, TEXT(""), MP_FrontMaterial)
            && (Alpha || MEL::ConnectMaterialProperty(Texture, TEXT("A"), MP_OpacityMask));
    }

    bool Outline()
    {
        Material->TwoSided = true;
        Material->BlendMode = BLEND_Masked;
        auto* Unlit = Node<UMaterialExpressionSubstrateUnlitBSDF>(-150,0);
        auto* Pigment = Texture2D("BaseColorTexture",-900,0);
        auto* Ink = Custom(-350,-120,TEXT("Local ink tint"),CMOT_Float3,
            TEXT("float peak = max(max(Paint.r, Paint.g), Paint.b);\n")
            TEXT("float3 tint = (Paint + 0.045) / (peak + 0.045);\n")
            TEXT("return Color * lerp(1.0, (0.24 + 1.30*tint) * (0.68 + 0.32*saturate(peak)), saturate(Follow));"),
            {{"Paint",Pigment},{"Color",Color("OutlineColor",{0.06f,0.045f,0.05f},-650,-270)},
             {"Follow",Scalar("OutlineTintFromTexture",0.f,-650,-120)}});
        Unlit->EmissiveColor.Connect(0, Ink);

        // Keep only back faces and cut away the same texels as the original masked surface.
        auto* Flip = Node<UMaterialExpressionMultiply>(-700,200);
        Flip->A.Connect(0, Node<UMaterialExpressionTwoSidedSign>(-900,200));
        Flip->ConstB = -0.5f;
        auto* Back = Node<UMaterialExpressionAdd>(-500,200);
        Back->A.Connect(0, Flip);
        Back->ConstB = 0.5f;
        auto* Mask = Node<UMaterialExpressionMultiply>(-350,200);
        Mask->B.Connect(0, Back);
        auto* Coverage = Node<UMaterialExpressionLinearInterpolate>(-560,360);
        Coverage->ConstA = 1.f;
        if (!MEL::ConnectMaterialExpressions(Pigment, TEXT("A"), Coverage, TEXT("B"))) return false;
        Coverage->Alpha.Connect(0,Scalar("OutlineUseAlpha",0.f,-800,430));
        Mask->A.Connect(0,Coverage);

        // The pivot direction closes split edges on convex props. Characters follow vertex normals.
        auto* Position = Node<UMaterialExpressionWorldPosition>(-1500,500);
        Position->WorldPositionShaderOffset = WPT_ExcludeAllShaderOffsets;
        auto* Pivot = Node<UMaterialExpressionObjectPositionWS>(-1500,620);
        // Scaling a cube into a floor must not flatten the vertical stroke into subpixels.
        auto* Extent = Node<UMaterialExpressionMax>(-1720,750);
        Extent->A.Connect(0, Node<UMaterialExpressionObjectBounds>(-1970,750));
        Extent->ConstB = 0.001f;
        auto* Delta = Binary<UMaterialExpressionSubtract>(-1720,560,Position,Pivot);
        auto* Radial = Node<UMaterialExpressionNormalize>(-1150,560);
        Radial->VectorInput.Connect(0, Binary<UMaterialExpressionDivide>(-1450,560,Delta,Extent));
        auto* Direction = Node<UMaterialExpressionLinearInterpolate>(-950,450);
        Direction->A.Connect(0, Node<UMaterialExpressionVertexNormalWS>(-1150,420));
        Direction->B.Connect(0, Radial);
        Direction->Alpha.Connect(0, Scalar("OutlineFromPivot",0.f,-1150,700));

        auto* Camera = Node<UMaterialExpressionCameraPositionWS>(-1500,840);
        auto* ToEye = Binary<UMaterialExpressionSubtract>(-1200,840,Camera,Position);
        auto* TanHalf = Node<UMaterialExpressionViewProperty>(-1200,990);
        TanHalf->Property = MEVP_TanHalfFieldOfView;
        auto* ViewSize = Node<UMaterialExpressionViewProperty>(-1200,1130);
        ViewSize->Property = MEVP_ViewSize;
        auto* WidthMask = Texture2D("OutlineWidthTexture",-900,1260);
        WidthMask->MipValueMode = TMVM_MipLevel;
        WidthMask->ConstMipValue = 0;
        // Project the extrusion in view space. Using view depth avoids wider
        // strokes at the edge of a wide lens. The depth bias travels on the eye ray.
        auto ToView = [&](UMaterialExpression* Input, int32 Y)
        {
            auto* Transform = Node<UMaterialExpressionTransform>(-730,Y);
            Transform->TransformSourceType = TRANSFORMSOURCE_World;
            Transform->TransformType = TRANSFORM_View;
            Transform->Input.Connect(0, Input);
            return Transform;
        };
        auto* Offset = Custom(-440,640,TEXT("Projected outline width"),CMOT_Float3,
            TEXT("float z = max(abs(ToEye.z), 0.001);\n")
            TEXT("float2 slope = ToEye.xy / (ToEye.z < 0.0 ? -z : z);\n")
            TEXT("float2 planar = Direction.xy - slope * Direction.z;\n")
            TEXT("float units = 2.0 * z * TanHalf.x / max(ViewSize.x, 1.0);\n")
            TEXT("float stroke = clamp(Width * WidthMask.r * units, 0.0, max(MaxWidth, 0.0));\n")
            TEXT("float2 offset = planar * (stroke / max(length(planar), 0.24));\n")
            TEXT("return float3(offset,0) - normalize(ToEye) * Bias * clamp(z / 500.0, 0.24, 4.0);"),
            {{"Direction",ToView(Direction,460)}, {"ToEye",ToView(ToEye,660)}, {"TanHalf", TanHalf}, {"ViewSize", ViewSize},
             {"WidthMask", WidthMask}, {"Width", Scalar("OutlineWidth",1.f,-900,800,0.f,6.f)},
             {"MaxWidth", Scalar("OutlineMaxWidth",2.f,-900,940,0.f,10.f)},
             {"Bias", Scalar("OutlineDepthBias",1.f,-900,1080,0.f,10.f)}});
        auto* WPO = Node<UMaterialExpressionTransform>(-150,640);
        WPO->TransformSourceType = TRANSFORMSOURCE_View;
        WPO->TransformType = TRANSFORM_World;
        WPO->Input.Connect(0,Offset);
        return MEL::ConnectMaterialProperty(Unlit, TEXT(""), MP_FrontMaterial)
            && MEL::ConnectMaterialProperty(Mask, TEXT(""), MP_OpacityMask)
            && MEL::ConnectMaterialProperty(WPO, TEXT(""), MP_WorldPositionOffset);
    }
};

UMaterial* CreateMaterial(const FString& Folder, const FString& Name, FString& Error,
                          UToonProfile* Profile = nullptr, const FMinToonSettings& Settings = {}, float Rim = 0.f,
                          UTexture2D* FaceMask = nullptr, EKind Kind = EKind::Starter)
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
    if (Kind == EKind::Glass || Kind == EKind::IrisGlass)
    {
        Material->BlendMode = BLEND_Translucent;
        Material->TranslucencyLightingMode = TLM_SurfacePerPixelLighting;
        Material->TranslucencyPass = MTP_BeforeDOF;
    }
    if (Kind == EKind::HairGlint)
    {
        Material->BlendMode = BLEND_Additive;
        Material->TranslucencyPass = MTP_BeforeDOF;
    }
    FGraph Graph{Material};
    const bool bConnected = Kind == EKind::HairGlint ? Graph.HairGlint() :
        Profile ? Graph.Toon(Profile, Settings, Rim, FaceMask, Kind) : Graph.Outline();
    if (!bConnected)
    {
        Error = TEXT("Could not connect material outputs on ") + Name;
        return nullptr;
    }
    MEL::LayoutMaterialExpressions(Material);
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
    // Saving records package dirtiness too, even when creation was outside undo.
    TGuardValue<ITransaction*> SuppressTransaction(GUndo, nullptr);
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
    // Saved assets outlive the transaction that applies them to a level.
    TGuardValue<ITransaction*> SuppressTransaction(GUndo, nullptr);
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
    Names.Add(TEXT("M_Translucent"), TEXT("M_MinToon_Translucent"));
    Names.Add(TEXT("M_Iris"), TEXT("M_MinToon_Iris"));
    Names.Add(TEXT("M_IrisTranslucent"), TEXT("M_MinToon_IrisTranslucent"));
    Names.Add(TEXT("M_HairGlint"), TEXT("M_MinToon_HairGlint"));
    Names.Add(TEXT("FaceSDF"), TEXT("T_MinToon_FaceSDF"));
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
        UClass* Type = Pair.Key == TEXT("FaceSDF") ? UTexture2D::StaticClass()
            : Pair.Key.StartsWith(TEXT("TP_")) ? UToonProfile::StaticClass()
            : Pair.Key.StartsWith(TEXT("MI_")) ? MIC::StaticClass() : UMaterial::StaticClass();
        if (!Asset || !Asset->IsA(Type)) { Error = TEXT("Invalid MinToon asset at ") + Path; return {}; }
        Assets.Add(Pair.Key, Asset);
    }
    if (Assets.Num() == Names.Num()) return Assets;
    if (Assets.Contains(TEXT("M_Face")) && !Assets.Contains(TEXT("M_Iris")))
    {
        Error = TEXT("Older or incomplete MinToon library at ") + Root + TEXT(". Select the original materials and use a new Root.");
        return {};
    }
    if (!Assets.IsEmpty()) { Error = TEXT("Incomplete style library at ") + Root; return {}; }

    TGuardValue<ITransaction*> SuppressTransaction(GUndo, nullptr);
    auto* FaceMask = CreateFaceMask(Root, Names[TEXT("FaceSDF")], nullptr, INDEX_NONE, Error);
    if (!FaceMask) return {};
    Assets.Add(TEXT("FaceSDF"), FaceMask);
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
        Settings.DiffuseIndirectScale = Part.DiffuseIndirect;
        Settings.SpecularIndirectScale = Part.SpecularIndirect;
        auto* Profile = CreateProfile(Root, Names[TP], Settings, &Part);
        if (!Profile) { Error = TEXT("Cannot create ") + Names[TP]; return {}; }
        auto* Parent = CreateMaterial(Root, Names[M], Error, Profile, Settings, 0.f,
                                      Part.Name == TEXT("Face") ? FaceMask : nullptr,
                                      Part.Name == TEXT("Hair") ? EKind::Hair : EKind::Body);
        if (!Parent) return {};
        auto* Instance = CreateInstance(Root, Names[MI], Outline);
        if (!Instance) { Error = TEXT("Cannot create ") + Names[MI]; return {}; }
        MEL::SetMaterialInstanceScalarParameterValue(Instance, "OutlineWidth", Part.Width);
        MEL::SetMaterialInstanceScalarParameterValue(Instance, "OutlineFromPivot", Part.FromPivot);
        if (Part.Name != TEXT("Background"))
        {
            const FLinearColor Ink = Part.Name == TEXT("Face") ? FLinearColor(0.115f,0.038f,0.043f)
                : Part.Name == TEXT("Hair") ? FLinearColor(0.012f,0.012f,0.012f) : FLinearColor(0.024f,0.024f,0.024f);
            MEL::SetMaterialInstanceVectorParameterValue(Instance, "OutlineColor", Ink);
            MEL::SetMaterialInstanceScalarParameterValue(Instance, "OutlineTintFromTexture", 0.66f);
            MEL::SetMaterialInstanceScalarParameterValue(Instance, "OutlineDepthBias", Part.Name == TEXT("Hair") ? 0.48f : 0.9f);
        }
        MEL::UpdateMaterialInstance(Instance);
        Assets.Add(TP, Profile);
        Assets.Add(M, Parent);
        Assets.Add(MI, Instance);
    }
    FMinToonSettings Eye;
    Eye.BaseColor = FLinearColor::White;
    Eye.Roughness = 0.7f;
    for (EKind Kind : {EKind::Iris, EKind::IrisGlass})
    {
        const FString Key = Kind == EKind::Iris ? TEXT("M_Iris") : TEXT("M_IrisTranslucent");
        auto* Iris = CreateMaterial(Root, Names[Key], Error, CastChecked<UToonProfile>(Assets[TEXT("TP_Face")]),
                                    Eye, 0.f, FaceMask, Kind);
        if (!Iris) return {};
        Assets.Add(Key, Iris);
    }
    auto* Glint = CreateMaterial(Root, Names[TEXT("M_HairGlint")], Error, nullptr, {}, 0.f, nullptr, EKind::HairGlint);
    if (!Glint) return {};
    Assets.Add(TEXT("M_HairGlint"), Glint);
    FMinToonSettings Glass;
    Glass.BaseColor = FLinearColor::White;
    Glass.Roughness = 0.25f;
    auto* Transparent = CreateMaterial(Root, Names[TEXT("M_Translucent")], Error,
        CastChecked<UToonProfile>(Assets[TEXT("TP_Body")]), Glass, 0.05f, nullptr, EKind::Glass);
    if (!Transparent) return {};
    Assets.Add(TEXT("M_Translucent"), Transparent);
    TArray<UObject*> Created;
    Assets.GenerateValueArray(Created);
    if (!Save(Created, Error)) return {};
    return Assets;
}
