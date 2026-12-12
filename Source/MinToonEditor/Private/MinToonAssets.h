#pragma once

#include "CoreMinimal.h"

class UMaterialInstanceConstant;
class UMaterialInterface;

namespace MinToon
{
    UMaterialInstanceConstant* CreateInstance(const FString& Folder, const FString& Name, UMaterialInterface* Parent);
    bool Save(const TArray<UObject*>& Assets, FString& Error);
}
