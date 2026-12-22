#pragma once

#include "CoreMinimal.h"

class UMaterialInstanceConstant;
class UMaterialInterface;
class USkeletalMesh;
class UTexture2D;

namespace MinToon
{
    UMaterialInstanceConstant* CreateInstance(const FString& Folder, const FString& Name, UMaterialInterface* Parent);
    UTexture2D* CreateFaceMask(const FString& Folder, const FString& Name, const USkeletalMesh* Mesh, int32 Slot, FString& Error, bool bIris = false);
    // Shadow thresholds of the skin around the eyes: X for the eye on the sun's side, Y for the
    // other. Reads the authored map if there is one. Zero when the mesh has no eyes to measure.
    FVector2f EyeShadowLimits(const USkeletalMesh* Mesh, int32 FaceSlot, const TSet<int32>& EyeSlots, UTexture2D* Authored);
    bool Save(const TArray<UObject*>& Assets, FString& Error);
}
