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
    bool Save(const TArray<UObject*>& Assets, FString& Error);
}
