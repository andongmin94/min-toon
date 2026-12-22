#include "MinToonLibrary.h"
#include "MinToonAssets.h"

#include "Animation/AnimSequence.h"
#include "Animation/PoseAsset.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Editor.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/ToonProfile.h"
#include "Engine/Texture.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Subsystems/EditorActorSubsystem.h"
#include "Subsystems/EditorAssetSubsystem.h"

namespace
{
using MEL = UMaterialEditingLibrary;
using MIC = UMaterialInstanceConstant;

FString AssetName(const FString& Text)
{
    FString Name;
    bool bSeparator = false;
    for (TCHAR C : Text)
    {
        if (FChar::IsAlnum(C))
        {
            if (bSeparator && !Name.IsEmpty()) Name += TEXT("_");
            Name.AppendChar(C);
            bSeparator = false;
        }
        else bSeparator = true;
    }
    // Preserve distinct actor folders even for labels that sanitize to the same ASCII name.
    if (Name.IsEmpty() || Name.Len() > 48 || Text.Len() != Name.Len())
    {
        const FString Stem = Name.IsEmpty() ? TEXT("Slot") : Name.Left(39);
        return FString::Printf(TEXT("%s_%08X"), *Stem, FCrc::StrCrc32(*Text));
    }
    return Name;
}

// Texture atlases can be shared by hair, clothing and eyes. Classify the slot itself.
enum class EPart : uint8
{
    Body, Cloth, Trim, Skin, Eyewear, Lens, Face, Eye, Iris, Ink, Mouth, Teeth, Hair, HairGlint, Background
};

bool IsGenericSlot(FString Name)
{
    if (Name == TEXT("None")) return true;
    Name.RemoveFromStart(TEXT("Material"));
    Name.RemoveFromStart(TEXT("Slot"));
    Name.RemoveFromStart(TEXT("_"));
    return Name.IsEmpty() || Name.IsNumeric();
}

EPart Classify(const FString& Hint)
{
    FString Name = Hint.ToLower();
    Name.RemoveFromStart(TEXT("mi_"));
    Name.RemoveFromStart(TEXT("mat_"));
    Name.RemoveFromStart(TEXT("m_"));
    Name.RemoveFromStart(TEXT("material_"));
    Name.RemoveFromStart(TEXT("slot_"));
    Name.ReplaceInline(TEXT("_"), TEXT(""));
    Name.ReplaceInline(TEXT(" "), TEXT(""));
    const auto Has = [&](std::initializer_list<const TCHAR*> Tokens)
    {
        for (const TCHAR* Token : Tokens) if (Name.Contains(Token, ESearchCase::CaseSensitive)) return true;
        return false;
    };

    // Do not confuse accessories or the scalp with the face, hair or eyes.
    if (Has({TEXT("lens"), TEXT("렌즈"), TEXT("鏡片"), TEXT("镜片"), TEXT("レンズ")})) return EPart::Lens;
    if (Has({TEXT("glasses"), TEXT("eyewear"), TEXT("eyeglass"), TEXT("眼鏡"), TEXT("眼镜"), TEXT("안경")})) return EPart::Eyewear;
    if (Has({TEXT("calvarium"), TEXT("facemask"), TEXT("scalp")})) return EPart::Body;
    if (Has({TEXT("hairpin"), TEXT("hairclip"), TEXT("hairband"), TEXT("accessory"), TEXT("ornament"), TEXT("brooch"), TEXT("jewel"),
             TEXT("metal"), TEXT("buckle"), TEXT("button"), TEXT("髪飾"), TEXT("发卡"), TEXT("发饰"), TEXT("饰"), TEXT("飾"),
             TEXT("보석"), TEXT("금속"), TEXT("장식")})) return EPart::Trim;
    if (Has({TEXT("brow"), TEXT("lash"), TEXT("eyeline"), TEXT("eyelid"), TEXT("眉"), TEXT("睫"),
             TEXT("まつげ"), TEXT("まつ毛"), TEXT("二重"), TEXT("눈썹"), TEXT("아이라인"), TEXT("アイライン")})) return EPart::Ink;
    if (Has({TEXT("teeth"), TEXT("tooth"), TEXT("fang"), TEXT("歯"), TEXT("齿"), TEXT("齒"),
             TEXT("치아"), TEXT("이빨")})) return EPart::Teeth;
    if (Name == TEXT("입") || Name == TEXT("口") ||
        Has({TEXT("mouth"), TEXT("tongue"), TEXT("lips"), TEXT("口内"), TEXT("口腔"), TEXT("舌"),
             TEXT("唇"), TEXT("입술"), TEXT("입안"), TEXT("혀")})) return EPart::Mouth;
    if (Has({TEXT("hair"), TEXT("bangs"), TEXT("髪"), TEXT("髮"), TEXT("头发"), TEXT("前发"), TEXT("后发"),
             TEXT("머리카락"), TEXT("앞머리"), TEXT("뒷머리"), TEXT("헤어")}) || Name == TEXT("发") || Name == TEXT("发+"))
    {
        // PMX '+': a separate specular layer drawn over the same hair geometry.
        if (Name.EndsWith(TEXT("+")) || Has({TEXT("glint"), TEXT("shine"), TEXT("gloss"), TEXT("highlight"), TEXT("光沢"),
                                             TEXT("高光"), TEXT("ハイライト"), TEXT("하이라이트")})) return EPart::HairGlint;
        return EPart::Hair;
    }
    if (Has({TEXT("eyewhite"), TEXT("sclera"), TEXT("白目"), TEXT("眼白"), TEXT("흰자"),
             TEXT("eyehighlight"), TEXT("아이하이라이트"), TEXT("瞳ハイライト"), TEXT("瞳高光")}))
        return EPart::Eye;
    if (Name == TEXT("目") || Name == TEXT("眼") || Name == TEXT("눈")
        || Has({TEXT("iris"), TEXT("pupil"), TEXT("瞳"), TEXT("黒目"), TEXT("黑目"), TEXT("虹彩"), TEXT("눈동자"), TEXT("홍채")}))
        return EPart::Iris;
    if (Has({TEXT("eye"), TEXT("星目"), TEXT("眼睛"), TEXT("アイホワイト")})) return EPart::Eye;
    if ((Name.StartsWith(TEXT("颜")) || Name.StartsWith(TEXT("顔")) || Name.StartsWith(TEXT("顏")))
        && Name.Len() > 1 && Name.Mid(1).IsNumeric()) return EPart::Eye;
    if (Name == TEXT("颜") || Name == TEXT("顔") || Name == TEXT("顏") || Name.StartsWith(TEXT("face"))
        || Name.Contains(TEXT("faceskin")) || Has({TEXT("脸"), TEXT("臉"), TEXT("얼굴")})) return EPart::Face;
    if (Has({TEXT("skin"), TEXT("neck"), TEXT("肌"), TEXT("피부")})) return EPart::Skin;
    if (Has({TEXT("cloth"), TEXT("shirt"), TEXT("coat"), TEXT("skirt"), TEXT("dress"), TEXT("pants"),
             TEXT("jacket"), TEXT("服"), TEXT("袖"), TEXT("裙"), TEXT("裤"), TEXT("의상"), TEXT("옷")})) return EPart::Cloth;
    return EPart::Body;
}

FString StyleName(EPart Role)
{
    switch (Role)
    {
        case EPart::Face: case EPart::Eye: case EPart::Iris: case EPart::Ink:
        case EPart::Mouth: case EPart::Teeth: return TEXT("Face");
        case EPart::Hair: case EPart::HairGlint: return TEXT("Hair");
        case EPart::Background: return TEXT("Background");
        default: return TEXT("Body");
    }
}

bool NeedsHull(EPart Role)
{
    return Role != EPart::Eye && Role != EPart::Iris && Role != EPart::Ink
        && Role != EPart::Mouth && Role != EPart::Teeth && Role != EPart::HairGlint;
}

FName Pick(const TArray<FName>& Names, std::initializer_list<const TCHAR*> Hints)
{
    for (const TCHAR* Hint : Hints)
    {
        if (Names.Contains(FName(Hint))) return FName(Hint);
    }
    for (const TCHAR* Hint : Hints)
    {
        for (FName Name : Names)
        {
            if (Name.ToString().Contains(Hint)) return Name;
        }
    }
    return NAME_None;
}

bool IsTransparent(const UMaterialInterface* Source)
{
    if (!Source) return false;
    const auto Blend = Source->GetBlendMode();
    return Blend == BLEND_Translucent || Blend == BLEND_TranslucentColoredTransmittance || Blend == BLEND_AlphaComposite;
}

void CopyClip(UMaterialInterface* Source, MIC* Target)
{
    auto& Overrides = Target->BasePropertyOverrides;
    Overrides.bOverride_OpacityMaskClipValue = true;
    Overrides.OpacityMaskClipValue = Source->GetOpacityMaskClipValue();
}

// Only accept assigned maps. MToon parents also expose placeholder textures on unused inputs.
UTexture2D* AssignedTexture(UMaterialInterface* Source, std::initializer_list<FName> Names)
{
    for (FName Name : Names)
    {
        UTexture* Value = nullptr;
        if (Source->GetTextureParameterValue(Name, Value, true) && Value && !Value->IsCurrentlyVirtualTextured())
        {
            if (auto* Texture = Cast<UTexture2D>(Value)) return Texture;
        }
    }
    return nullptr;
}

UTexture2D* AssignedAlbedo(UMaterialInterface* Source)
{
    return AssignedTexture(Source, {"mtoon_tex_MainTex", "gltf_tex_diffuse", "BaseColorTexture", "BaseColor", "Albedo", "Diffuse"});
}

UTexture2D* SourceFaceMask(UMaterialInterface* Source)
{
    if (!Source) return nullptr;
    if (auto* Field = AssignedTexture(Source, {"SourceFaceSDF", "FaceSDF"}))
    {
        if (Field->SRGB || Field->CompressionSettings == TC_Masks) return Field;
    }
    // Some VRMs carry a packed face map in a UV or rim slot. Ordinary masks must stay out.
    for (FName Input : {FName("mtoon_tex_UvAnimMaskTexture"), FName("mtoon_tex_UvAnimationMask"),
                        FName("mtoon_tex_RimTexture"), FName("mtoon_tex_RimMultiply")})
    {
        auto* Field = AssignedTexture(Source, {Input});
        if (!Field || !Field->SRGB) continue;
        const FString Name = Field->GetName().Replace(TEXT("_"), TEXT(""));
        if (Name.Contains(TEXT("FaceSDF")) || Name.Contains(TEXT("SDFFace"))) return Field;
    }
    return nullptr;
}

void CopySurface(UMaterialInterface* Source, MIC* Target)
{
    if (auto* Normal = AssignedTexture(Source, {"mtoon_tex_BumpMap", "mtoon_tex_Normal", "gltf_tex_normal", "NormalTexture", "NormalMap"}))
    {
        if (Normal->IsNormalMap())
        {
            float Scale = 1.f;
            if (!Source->GetScalarParameterValue(FName("mtoon_BumpScale"), Scale, true)
                && !Source->GetScalarParameterValue(FName("mtoon_NormalScale"), Scale, true))
                Source->GetScalarParameterValue(FName("NormalStrength"), Scale);
            MEL::SetMaterialInstanceTextureParameterValue(Target, "NormalTexture", Normal);
            MEL::SetMaterialInstanceScalarParameterValue(Target, "NormalStrength", Scale);
        }
    }
    if (auto* MatCap = AssignedTexture(Source, {"mtoon_tex_SphereAdd", "mtoon_tex_MatCap", "MatCapTexture"}))
    {
        if (MatCap->SRGB)
        {
            float Strength = 1.f;
            Source->GetScalarParameterValue(FName("MatCapStrength"), Strength);
            MEL::SetMaterialInstanceTextureParameterValue(Target, "MatCapTexture", MatCap);
            MEL::SetMaterialInstanceScalarParameterValue(Target, "MatCapStrength", Strength);
        }
    }

    FLinearColor Rim;
    if (Source->GetVectorParameterValue(FName("mtoon_RimColor"), Rim, true))
    {
        const bool bRim = !Rim.IsAlmostBlack();
        MEL::SetMaterialInstanceScalarParameterValue(Target, "RimStrength", bRim ? 1.f : 0.f);
        if (bRim)
        {
            MEL::SetMaterialInstanceVectorParameterValue(Target, "RimColor", Rim);
            float Power;
            if (Source->GetScalarParameterValue(FName("mtoon_RimFresnelPower"), Power, true))
                MEL::SetMaterialInstanceScalarParameterValue(Target, "RimPower", Power);
        }
    }
}

// Keep the imported albedo/tint editable independently of the part's color grade.
void SetPartDefaults(MIC* Instance, EPart Role)
{
    auto Scalar = [&](FName Key, float Value) { MEL::SetMaterialInstanceScalarParameterValue(Instance, Key, Value); };
    auto Tint = [&](FLinearColor Value) { MEL::SetMaterialInstanceVectorParameterValue(Instance, "StyleTint", Value); };
    switch (Role)
    {
        case EPart::Face: case EPart::Skin:
            Tint({1.f,0.89f,0.84f});
            break;
        case EPart::Lens:
            // Clear enough to read the eyes, while the glass itself stays visible.
            Scalar("LensClarity", 0.35f);
            Scalar("Specular", 0.08f);
            break;
        case EPart::Iris:
            Scalar("RimStrength", 0.f);
            break;
        case EPart::Eye: case EPart::Ink: case EPart::Teeth: case EPart::Mouth:
            if (Role == EPart::Ink) Tint({0.72f,0.60f,0.62f});
            if (Role == EPart::Mouth) Tint({0.77f,0.51f,0.54f});
            if (Role == EPart::Teeth) Tint({0.76f,0.69f,0.70f});
            Scalar("RimStrength", 0.f);
            break;
        case EPart::Cloth:
            Scalar("Roughness", 0.74f);
            break;
        case EPart::Trim:
            Scalar("Specular", 0.52f);
            Scalar("Roughness", 0.34f);
            break;
        default: break;
    }
}

void CopyLook(UMaterialInterface* Source, MIC* Target, bool bAdditive)
{
    TArray<FName> Names;
    MEL::GetTextureParameterNames(Source, Names);
    const FName TextureName = Pick(Names, {TEXT("mtoon_tex_MainTex"), TEXT("gltf_tex_diffuse"),
        TEXT("BaseColorTexture"), TEXT("BaseColor"), TEXT("Albedo"), TEXT("Diffuse")});
    UTexture* Texture = AssignedAlbedo(Source);
    if (!Texture && !TextureName.IsNone()) Source->GetTextureParameterValue(TextureName, Texture);
    if (!Texture)
    {
        for (UTexture* Used : MEL::GetUsedTextures(Source->GetMaterial()))
        {
            if (Used && Used->SRGB) { Texture = Used; break; }
        }
    }
    if (Texture) MEL::SetMaterialInstanceTextureParameterValue(Target, "BaseColorTexture", Texture);

    if (bAdditive) return;
    CopySurface(Source, Target);
    Names.Reset();
    MEL::GetVectorParameterNames(Source, Names);
    const FName TintName = Pick(Names, {TEXT("mtoon_Color"), TEXT("gltf_basecolor"), TEXT("BaseColor"), TEXT("Color"), TEXT("Tint")});
    FLinearColor Tint = FLinearColor::White;
    const bool bTint = !TintName.IsNone() && Source->GetVectorParameterValue(TintName, Tint);
    auto& Overrides = Target->BasePropertyOverrides;
    if (IsTransparent(Source))
    {
        float Opacity = 1.f;
        Source->GetScalarParameterValue(FName("Opacity"), Opacity);
        MEL::SetMaterialInstanceScalarParameterValue(Target, "Opacity", FMath::Clamp(Opacity * Tint.A, 0.f, 1.f));
        Tint.A = 1.f; // The opacity parameter now contains the source alpha.
    }
    else if (Source->GetBlendMode() == BLEND_Masked)
    {
        Overrides.bOverride_BlendMode = true;
        Overrides.BlendMode = BLEND_Masked;
        CopyClip(Source, Target);
    }
    if (bTint) MEL::SetMaterialInstanceVectorParameterValue(Target, "BaseColor", Tint);
    if (Source->IsTwoSided())
    {
        Overrides.bOverride_TwoSided = true;
        Overrides.TwoSided = true;
    }
}
}

TArray<UObject*> UMinToonLibrary::StylizeActor(AActor* Actor, const FString& Root, const FString& Part, bool bOutline, FString& Error)
{
    Error.Reset();
    TArray<UMeshComponent*> Components;
    if (IsValid(Actor)) Actor->GetComponents(Components);
    if (Components.IsEmpty()) { Error = TEXT("Select an actor with a mesh component."); return {}; }
    if (!Part.IsEmpty() && Part != TEXT("Face") && Part != TEXT("Hair") && Part != TEXT("Body") && Part != TEXT("Background"))
    {
        Error = TEXT("Unknown MinToon part: ") + Part;
        return {};
    }
    auto Library = EnsureStyleLibrary(Root + TEXT("/Style"), Error);
    if (!Error.IsEmpty()) return {};
    const FString Folder = Root / TEXT("Instances") / AssetName(Actor->GetActorLabel());
    auto* EditorAssets = GEditor->GetEditorSubsystem<UEditorAssetSubsystem>();
    TArray<UObject*> Created;
    auto InstanceFor = [&](const FString& Name, const FString& Key, UMaterialInterface* Source,
                           bool bHull, EPart Role, UTexture2D* Mask = nullptr,
                           UTexture2D* Authored = nullptr, FVector2f EyeLimits = FVector2f::ZeroVector) -> MIC*
    {
        const FString Path = Folder / Name;
        if (EditorAssets->DoesAssetExist(Path))
        {
            MIC* Existing = Cast<MIC>(EditorAssets->LoadAsset(Path));
            if (!Existing || Existing->Parent != Library[Key])
            {
                Error = TEXT("A different material already exists at ") + Path + TEXT(". Use a new actor label or asset root.");
                return nullptr;
            }
            return Existing;
        }
        // Undo restores the component's old bindings. The saved packages must remain valid.
        TGuardValue<ITransaction*> SuppressTransaction(GUndo, nullptr);
        MIC* Instance = MinToon::CreateInstance(Folder, Name, CastChecked<UMaterialInterface>(Library[Key]));
        if (!Instance) { Error = TEXT("Cannot create ") + Path; return nullptr; }
        if (!bHull && Source)
        {
            CopyLook(Source, Instance, Role == EPart::HairGlint);
            if (Role != EPart::HairGlint) SetPartDefaults(Instance, Role);
        }
        if (Key == TEXT("M_Translucent"))
        {
            MEL::SetMaterialInstanceToonProfileParameterValue(Instance, "ToonProfile",
                CastChecked<UToonProfile>(Library[TEXT("TP_") + StyleName(Role)]));
        }
        if (bHull && Mask)
        {
            MEL::SetMaterialInstanceTextureParameterValue(Instance, "OutlineWidthTexture", Mask);
            // A width map often protects pre-painted contours and fine facial features.
            // Keep the hull behind these layers, especially on a close-up.
            if (Role == EPart::Face) MEL::SetMaterialInstanceScalarParameterValue(Instance, "OutlineDepthBias", 3.6f);
        }
        else if (Mask && Role == EPart::Iris)
        {
            MEL::SetMaterialInstanceTextureParameterValue(Instance, "IrisCoordinates", Mask);
            MEL::SetMaterialInstanceScalarParameterValue(Instance, "IrisDefinition", 1.f);
        }
        else if (Mask || Authored)
        {
            if (Authored)
            {
                MEL::SetMaterialInstanceTextureParameterValue(Instance, Authored->SRGB ? "SourceFaceSDF" : "FaceSDF", Authored);
                if (Authored->SRGB) MEL::SetMaterialInstanceScalarParameterValue(Instance, "UseSourceFaceSDF", 1.f);
            }
            if (Mask)
            {
                MEL::SetMaterialInstanceTextureParameterValue(Instance, "FaceSDF", Mask);
                MEL::SetMaterialInstanceScalarParameterValue(Instance, "LipLineStrength", 0.86f);
                MEL::SetMaterialInstanceScalarParameterValue(Instance, "IrisDefinition", 1.f);
            }
            MEL::SetMaterialInstanceScalarParameterValue(Instance, "FaceShadowStrength", 1.f);
        }
        if (!bHull && (Key == TEXT("M_Face") || Role == EPart::Iris))
        {
            // Separate eye slots follow the skin's shadow. Brows, lashes and the mouth stay as painted.
            if (Role == EPart::Eye) MEL::SetMaterialInstanceScalarParameterValue(Instance, "FaceShadowEyeSlot", 1.f);
            if (Role == EPart::Eye || Role == EPart::Iris)
                MEL::SetMaterialInstanceScalarParameterValue(Instance, "FaceShadowStrength", 1.f);
            if (!EyeLimits.IsZero())
            {
                MEL::SetMaterialInstanceScalarParameterValue(Instance, "FaceShadowEyeNear", EyeLimits.X);
                MEL::SetMaterialInstanceScalarParameterValue(Instance, "FaceShadowEyeFar", EyeLimits.Y);
            }
        }
        if (bHull && Role == EPart::Eyewear)
        {
            // A frame is a few millimetres thick and sits close to the face. From a distance, a
            // stroke measured in pixels outgrows it and the depth bias sinks its lower rim into the skin.
            MEL::SetMaterialInstanceScalarParameterValue(Instance, "OutlineMaxWidth", 0.06f);
            MEL::SetMaterialInstanceScalarParameterValue(Instance, "OutlineDepthBias", 0.2f);
        }
        if (bHull)
        {
            if (Source->GetBlendMode() == BLEND_Masked)
            {
                CopyClip(Source, Instance);
                MEL::SetMaterialInstanceScalarParameterValue(Instance, "OutlineUseAlpha", 1.f);
            }
            UTexture* Texture = nullptr;
            if (Source->GetTextureParameterValue(FName("BaseColorTexture"), Texture) && Texture)
                MEL::SetMaterialInstanceTextureParameterValue(Instance, "BaseColorTexture", Texture);
        }
        MEL::UpdateMaterialInstance(Instance);
        Created.Add(Instance);
        return Instance;
    };
    // Do not leave the actor half converted if a later slot conflicts or a
    // package cannot be saved. Apply the bindings only after all saves succeed.
    struct FBindings
    {
        UMeshComponent* Mesh;
        TArray<UMaterialInterface*> Slots;
        TArray<TObjectPtr<UMaterialInterface>> Overlays;
    };
    TArray<FBindings> Pending;
    for (UMeshComponent* Mesh : Components)
    {
        const auto Slots = Mesh->GetMaterialSlotNames();
        const auto Materials = Mesh->GetMaterials();
        FBindings& Bindings = Pending.AddDefaulted_GetRef();
        Bindings.Mesh = Mesh;
        auto* Skinned = Cast<USkeletalMeshComponent>(Mesh);
        const USkeletalMesh* Asset = Skinned ? Skinned->GetSkeletalMeshAsset() : nullptr;
        int32 FaceSlot = INDEX_NONE;
        TSet<int32> EyeSlots;
        for (int32 I = 0; Asset && I < Slots.Num(); ++I)
        {
            const EPart Role = Classify(Slots[I].ToString());
            if (Role == EPart::Eye || Role == EPart::Iris) EyeSlots.Add(I);
            else if (Role == EPart::Face && FaceSlot == INDEX_NONE) FaceSlot = I;
        }
        const FVector2f EyeLimits = Materials.IsValidIndex(FaceSlot)
            ? MinToon::EyeShadowLimits(Asset, FaceSlot, EyeSlots, SourceFaceMask(Materials[FaceSlot])) : FVector2f::ZeroVector;
        for (int32 I = 0; I < Materials.Num(); ++I)
        {
            const FString Slot = Slots.IsValidIndex(I) ? Slots[I].ToString() : FString::Printf(TEXT("Slot%d"), I);
            const FString Name = FString::Printf(TEXT("MI_%s_%02d_%s"), *AssetName(Mesh->GetName()), I, *AssetName(Slot));
            // A generated instance has a different name and may now have an explicit white texture.
            // Remember only hints that cannot be reconstructed from the slot alone.
            static const FName HintTag(TEXT("MinToon.SlotHint"));
            FString Hint = Slot;
            if (Skinned && Materials[I])
            {
                if (Materials[I]->GetPackage()->GetName() == (Folder / Name))
                {
                    const FString SavedHint = EditorAssets->GetMetadataTag(Materials[I], HintTag);
                    if (!SavedHint.IsEmpty()) Hint = SavedHint;
                }
                else if (IsGenericSlot(Slot)) Hint = Materials[I]->GetName();
            }
            EPart Role = Skinned ? Classify(Hint) : EPart::Background;
            // An inherited white placeholder must not turn a hair slot into a luminous shell.
            if (Role == EPart::HairGlint && (!Materials[I] || !AssignedAlbedo(Materials[I])))
            {
                Role = EPart::Hair;
                Hint = TEXT("Hair");
            }
            if (!Part.IsEmpty() && Part != StyleName(Role))
            {
                Role = Part == TEXT("Hair") ? EPart::Hair : Part == TEXT("Background") ? EPart::Background
                    : Part == TEXT("Face") ? EPart::Face : EPart::Body;
            }
            const FString Style = StyleName(Role);
            const bool bTransparent = IsTransparent(Materials[I]);
            UTexture2D* Mask = nullptr;
            UTexture2D* Authored = nullptr;
            if (Role == EPart::Iris || (!bTransparent && Role == EPart::Face))
            {
                const bool bIris = Role == EPart::Iris;
                if (!bIris) Authored = SourceFaceMask(Materials[I]);
                // Authored sRGB shadows leave the linear mask free for lip and eye details.
                if (Asset && (!Authored || Authored->SRGB))
                {
                    const FString Type = bIris ? TEXT("Iris") : TEXT("FaceSDF");
                    const FString MaskFolder = Root / Type;
                    const FString MaskName = FString::Printf(TEXT("T_%s_%s_%08X_%02d"), *Type,
                        *AssetName(Asset->GetName()), FCrc::StrCrc32(*Asset->GetPathName()), I);
                    const FString Path = MaskFolder / MaskName;
                    if (EditorAssets->DoesAssetExist(Path))
                    {
                        Mask = Cast<UTexture2D>(EditorAssets->LoadAsset(Path));
                        if (!Mask) { Error = TEXT("Expected a mask at ") + Path; return {}; }
                    }
                    else
                    {
                        TGuardValue<ITransaction*> SuppressTransaction(GUndo, nullptr);
                        Mask = MinToon::CreateFaceMask(MaskFolder, MaskName, Asset, I, Error, bIris);
                        if (!Mask || !MinToon::Save({Mask}, Error)) return {};
                    }
                }
            }
            const FString Key = Role == EPart::HairGlint ? TEXT("M_HairGlint") :
                Role == EPart::Iris ? (bTransparent ? TEXT("M_IrisTranslucent") : TEXT("M_Iris")) :
                bTransparent ? TEXT("M_Translucent") : TEXT("M_") + Style;
            MIC* Material = InstanceFor(Name, Key, Materials[I], false, Role, Mask, Authored, EyeLimits);
            if (!Material) return {};
            if (Hint != Slot && Created.Contains(Material))
                EditorAssets->SetMetadataTag(Material, HintTag, Hint);
            Bindings.Slots.Add(Material);
            if (bOutline)
            {
                // A second stroke on painted eye and mouth details obscures the artwork.
                if (bTransparent || !NeedsHull(Role))
                {
                    Bindings.Overlays.Add(nullptr);
                    continue;
                }
                UTexture2D* WidthMask = Materials[I] ? AssignedTexture(Materials[I],
                    {"mtoon_tex_OutlineWidthTexture", "mtoon_tex_OutlineWidthMultiply"}) : nullptr;
                MIC* Outline = InstanceFor(Name + TEXT("_Outline"), TEXT("MI_Outline_") + Style, Material, true, Role,
                    WidthMask && WidthMask->SRGB ? WidthMask : nullptr);
                if (!Outline) return {};
                Bindings.Overlays.Add(Outline);
            }
        }
    }
    if (!MinToon::Save(Created, Error)) return {};
    for (const FBindings& Bindings : Pending)
    {
        UMeshComponent* Mesh = Bindings.Mesh;
        Mesh->Modify();
        for (int32 I = 0; I < Bindings.Slots.Num(); ++I)
            Mesh->SetMaterial(I, Bindings.Slots[I]);
        Mesh->SetOverlayMaterial(nullptr);
        Mesh->EmptyMaterialSlotsOverlayMaterial();
        Mesh->ApplyMaterialSlotsOverlayMaterial(Bindings.Overlays);
        Mesh->MarkRenderStateDirty();
    }
    UE_LOG(LogTemp, Display, TEXT("MinToon: stylized %s (%d new instances)."), *Actor->GetActorLabel(), Created.Num());
    return Created;
}

FString UMinToonLibrary::ApplyLightingPreset()
{
    auto* Actors = GEditor->GetEditorSubsystem<UEditorActorSubsystem>();
    const auto Level = Actors->GetAllLevelActors();
    auto FindOrSpawn = [&](UClass* Class, const TCHAR* Label, FVector Location = FVector::ZeroVector,
                           FRotator Rotation = FRotator::ZeroRotator) -> AActor*
    {
        for (AActor* Existing : Level)
        {
            if (Existing && Existing->IsA(Class)) return Existing;
        }
        AActor* Added = Actors->SpawnActorFromClass(Class, Location, Rotation);
        if (Added) Added->SetActorLabel(Label);
        return Added;
    };
    auto* Sun = FindOrSpawn(ADirectionalLight::StaticClass(), TEXT("MinToon Sun"), FVector(0,0,500), FRotator(-40,-35,0));
    auto* Atmosphere = FindOrSpawn(ASkyAtmosphere::StaticClass(), TEXT("MinToon Sky Atmosphere"));
    auto* Sky = FindOrSpawn(ASkyLight::StaticClass(), TEXT("MinToon Sky Light"));
    auto* Fog = FindOrSpawn(AExponentialHeightFog::StaticClass(), TEXT("MinToon Height Fog"));
    auto* Volume = Cast<APostProcessVolume>(FindOrSpawn(APostProcessVolume::StaticClass(), TEXT("MinToon Post Process")));
    if (!Sun || !Atmosphere || !Sky || !Fog || !Volume) return TEXT("Could not create lighting actors.");

    auto* Key = Sun->FindComponentByClass<UDirectionalLightComponent>();
    auto* Fill = Sky->FindComponentByClass<USkyLightComponent>();
    auto* Haze = Fog->FindComponentByClass<UExponentialHeightFogComponent>();
    if (!Key || !Fill || !Haze) return TEXT("Missing lighting components.");
    Key->Modify();
    Key->SetMobility(EComponentMobility::Movable);
    Key->SetAtmosphereSunLight(true);
    Key->SetLightSourceAngle(0.35f);
    // Balance the warm atmospheric transmittance at the preset's sun elevation.
    Key->SetLightColor(FLinearColor(0.74f,0.84f,1.f));
    Fill->Modify();
    Fill->SetMobility(EComponentMobility::Movable);
    Fill->SetRealTimeCapture(true);
    Fill->SetIntensity(1.35f);
    Fill->SetLightColor(FLinearColor(0.85f,0.9f,1.f));
    Haze->Modify();
    Haze->SetFogDensity(0.02f);
    Haze->SetFogInscatteringColor(FLinearColor(0.55f,0.65f,0.85f));
    Volume->Modify();
    Volume->bUnbound = true;
    auto& S = Volume->Settings;
    S.bOverride_BloomIntensity = S.bOverride_ColorSaturation = S.bOverride_ColorContrast = true;
    S.bOverride_VignetteIntensity = S.bOverride_FilmGrainIntensity = true;
    S.BloomIntensity = 0.6f;
    S.ColorSaturation = FVector4(1.40,1.40,1.40,1.0);
    S.ColorContrast = FVector4(1.04,1.04,1.04,1.0);
    S.VignetteIntensity = 0.25f;
    S.FilmGrainIntensity = 0.f;
    Volume->PostEditChange();
    return {};
}

FString UMinToonLibrary::RefreshFacePose(UPoseAsset* Pose)
{
    if (!IsValid(Pose) || !Pose->SourceAnimation) return TEXT("Face pose has no source animation.");
    if (Pose->SourceAnimationRawDataGUID == Pose->GetSourceAnimationGuid()) return {};
    const TArray<FName> Names = Pose->GetPoseFNames();
    if (Names.IsEmpty() || Names.Num() != Pose->SourceAnimation->GetNumberOfSampledKeys())
        return TEXT("Face pose count differs from its source animation. Check the import before saving.");
    Pose->Modify();
    Pose->UpdatePoseFromAnimation(Pose->SourceAnimation);
    Pose->PostEditChange();
    if (Pose->GetPoseFNames() != Names || Pose->SourceAnimationRawDataGUID != Pose->GetSourceAnimationGuid())
        return TEXT("Refreshing the face pose changed the pose names or left it out of sync.");
    return {};
}
