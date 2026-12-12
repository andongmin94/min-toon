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

FString SlotPart(const FString& Slot)
{
    if (Slot.Contains(TEXT("hair"))) return TEXT("Hair");
    for (const TCHAR* Hint : {TEXT("face"), TEXT("eye"), TEXT("mouth"), TEXT("brow"), TEXT("lash"), TEXT("teeth"), TEXT("tongue")})
    {
        if (Slot.Contains(Hint)) return TEXT("Face");
    }
    return TEXT("Body");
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

bool IsFaceSkin(const FString& Name)
{
    if (!Name.Contains(TEXT("Face"))) return false;
    for (const TCHAR* Detail : {TEXT("Eye"), TEXT("Brow"), TEXT("Mouth"), TEXT("Lash"), TEXT("Calvarium"), TEXT("Teeth"), TEXT("Tongue")})
        if (Name.Contains(Detail)) return false;
    return true;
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

void CopyLook(UMaterialInterface* Source, MIC* Target)
{
    TArray<FName> Names;
    MEL::GetTextureParameterNames(Source, Names);
    const FName TextureName = Pick(Names, {TEXT("mtoon_tex_MainTex"), TEXT("gltf_tex_diffuse"),
        TEXT("BaseColorTexture"), TEXT("BaseColor"), TEXT("Albedo"), TEXT("Diffuse")});
    UTexture* Texture = nullptr;
    if (!TextureName.IsNone()) Source->GetTextureParameterValue(TextureName, Texture);
    if (!Texture)
    {
        for (UTexture* Used : MEL::GetUsedTextures(Source->GetMaterial()))
        {
            if (Used && Used->SRGB) { Texture = Used; break; }
        }
    }
    if (Texture) MEL::SetMaterialInstanceTextureParameterValue(Target, "BaseColorTexture", Texture);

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
                           bool bHull, const FString& Style, UTexture2D* Mask = nullptr) -> MIC*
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
        if (!bHull && Source) CopyLook(Source, Instance);
        if (Key == TEXT("M_Translucent"))
        {
            MEL::SetMaterialInstanceToonProfileParameterValue(Instance, "ToonProfile",
                CastChecked<UToonProfile>(Library[TEXT("TP_") + Style]));
        }
        if (Mask)
        {
            MEL::SetMaterialInstanceTextureParameterValue(Instance, "FaceSDF", Mask);
            MEL::SetMaterialInstanceScalarParameterValue(Instance, "FaceShadowStrength", 1.f);
        }
        if (bHull && Source->GetBlendMode() == BLEND_Masked)
        {
            CopyClip(Source, Instance);
            UTexture* Texture = nullptr;
            if (Source->GetTextureParameterValue(FName("BaseColorTexture"), Texture) && Texture)
                MEL::SetMaterialInstanceTextureParameterValue(Instance, "BaseColorTexture", Texture);
        }
        MEL::UpdateMaterialInstance(Instance);
        Created.Add(Instance);
        return Instance;
    };
    for (UMeshComponent* Mesh : Components)
    {
        const auto Slots = Mesh->GetMaterialSlotNames();
        const auto Materials = Mesh->GetMaterials();
        TArray<TObjectPtr<UMaterialInterface>> Overlays;
        Mesh->Modify();
        for (int32 I = 0; I < Materials.Num(); ++I)
        {
            const FString Slot = Slots.IsValidIndex(I) ? Slots[I].ToString() : FString::Printf(TEXT("Slot%d"), I);
            const FString Style = !Part.IsEmpty() ? Part : Mesh->IsA<USkeletalMeshComponent>() ? SlotPart(Slot) : TEXT("Background");
            const FString Name = FString::Printf(TEXT("MI_%s_%02d_%s"), *AssetName(Mesh->GetName()), I, *AssetName(Slot));
            const bool bTransparent = IsTransparent(Materials[I]);
            UTexture2D* Mask = nullptr;
            if (!bTransparent && Style == TEXT("Face") && (IsFaceSkin(Slot) || (!Part.IsEmpty() && Materials.Num() == 1)))
            {
                if (auto* Skinned = Cast<USkeletalMeshComponent>(Mesh))
                {
                    if (const USkeletalMesh* Asset = Skinned->GetSkeletalMeshAsset())
                    {
                        const FString MaskFolder = Root / TEXT("FaceSDF");
                        const FString MaskName = FString::Printf(TEXT("T_FaceSDF_%s_%08X_%02d"),
                            *AssetName(Asset->GetName()), FCrc::StrCrc32(*Asset->GetPathName()), I);
                        const FString Path = MaskFolder / MaskName;
                        if (EditorAssets->DoesAssetExist(Path))
                        {
                            Mask = Cast<UTexture2D>(EditorAssets->LoadAsset(Path));
                            if (!Mask) { Error = TEXT("Expected a face mask at ") + Path; return {}; }
                        }
                        else
                        {
                            TGuardValue<ITransaction*> SuppressTransaction(GUndo, nullptr);
                            Mask = MinToon::CreateFaceMask(MaskFolder, MaskName, Asset, I, Error);
                            if (!Mask || !MinToon::Save({Mask}, Error)) return {};
                        }
                    }
                }
            }
            const FString Key = bTransparent ? TEXT("M_Translucent") : TEXT("M_") + Style;
            MIC* Material = InstanceFor(Name, Key, Materials[I], false, Style, Mask);
            if (!Material) return {};
            Mesh->SetMaterial(I, Material);
            if (bOutline)
            {
                // A masked back-face hull would show through glass. Keep the slot indices aligned.
                if (bTransparent)
                {
                    Overlays.Add(nullptr);
                    continue;
                }
                MIC* Outline = InstanceFor(Name + TEXT("_Outline"), TEXT("MI_Outline_") + Style, Material, true, Style);
                if (!Outline) return {};
                Overlays.Add(Outline);
            }
        }
        Mesh->SetOverlayMaterial(nullptr);
        Mesh->EmptyMaterialSlotsOverlayMaterial();
        Mesh->ApplyMaterialSlotsOverlayMaterial(Overlays);
        Mesh->MarkRenderStateDirty();
    }
    if (!MinToon::Save(Created, Error)) return {};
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
    Key->SetLightColor(FLinearColor(1.f,0.95f,0.88f));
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
    S.ColorSaturation = FVector4(1.08,1.08,1.08,1.0);
    S.ColorContrast = FVector4(0.95,0.95,0.95,1.0);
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
