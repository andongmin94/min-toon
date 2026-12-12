#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "MinToonLibrary.generated.h"

class UPoseAsset;

USTRUCT(BlueprintType)
struct MINTOONEDITOR_API FMinToonSettings
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="MinToon")
    FLinearColor BaseColor = FLinearColor(0.65f, 0.35f, 0.18f);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="MinToon", meta=(ClampMin="0", ClampMax="1"))
    float Roughness = 0.6f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="MinToon", meta=(ClampMin="0", ClampMax="1"))
    float Specular = 0.35f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="MinToon", meta=(ClampMin="-1", ClampMax="1"))
    float Anisotropy = 0.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="MinToon", meta=(ClampMin="0"))
    float DiffuseIndirectScale = 0.35f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="MinToon", meta=(ClampMin="0"))
    float SpecularIndirectScale = 0.2f;
};

/** Editor authoring commands. An empty error string means success. */
UCLASS()
class MINTOONEDITOR_API UMinToonLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

public:
    UFUNCTION(BlueprintCallable, Category="MinToon")
    static FString CheckRenderer();

    UFUNCTION(BlueprintCallable, Category="MinToon")
    static TArray<UObject*> CreateStarterAssets(const FString& Root, const FMinToonSettings& Settings, FString& Error);

    UFUNCTION(BlueprintCallable, Category="MinToon")
    static TMap<FString, UObject*> EnsureStyleLibrary(const FString& Root, FString& Error);

    UFUNCTION(BlueprintCallable, Category="MinToon")
    static TArray<UObject*> StylizeActor(AActor* Actor, const FString& Root, const FString& Part, bool bOutline, FString& Error);

    UFUNCTION(BlueprintCallable, Category="MinToon")
    static FString ApplyLightingPreset();

    /** Rebuild an imported face pose from its linked source animation if it has changed. */
    UFUNCTION(BlueprintCallable, Category="MinToon")
    static FString RefreshFacePose(UPoseAsset* Pose);
};
