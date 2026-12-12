#include "MinToonAssets.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "Rendering/SkeletalMeshLODModel.h"
#include "Rendering/SkeletalMeshModel.h"
#include "SkeletalMeshTypes.h"
#include "UObject/Package.h"

namespace
{
// Store separate light-direction thresholds for the two sides. Atlas UVs need not be symmetric.
FColor EncodeDistance(float Distance)
{
    const uint8 Right = FMath::RoundToInt(255.f * FMath::Clamp(0.5f + Distance, 0.f, 1.f));
    return FColor(Right, 255 - Right, 0);
}

bool RasterizeFace(const USkeletalMesh* Mesh, int32 Slot, int32 Size, TArray<FColor>& Pixels)
{
    const FSkeletalMeshModel* Model = Mesh->GetImportedModel();
    if (!Model || Model->LODModels.IsEmpty()) return false;
    const FSkeletalMeshLODModel& LOD = Model->LODModels[0];
    if (!LOD.NumTexCoords) return false;

    // The signed distance to the head's midplane is linear within a triangle.
    // Use the face slot's local width, not the full bounds of a T-posed character.
    FBox3f Bounds(ForceInit);
    for (const FSkelMeshSection& Section : LOD.Sections)
    {
        if (Section.MaterialIndex != Slot) continue;
        for (const FSoftSkinVertex& V : Section.SoftVertices) Bounds += V.Position;
    }
    if (!Bounds.IsValid || Bounds.GetSize().X < UE_SMALL_NUMBER) return false;
    const float Center = Bounds.GetCenter().X;
    const float Width = Bounds.GetSize().X;
    int32 Coverage = 0;
    for (const FSkelMeshSection& Section : LOD.Sections)
    {
        if (Section.MaterialIndex != Slot || Section.SoftVertices.IsEmpty()) continue;
        auto Vertex = [&](uint32 Index) -> const FSoftSkinVertex&
        {
            return Section.SoftVertices[LOD.IndexBuffer[Index] - Section.BaseVertexIndex];
        };
        for (uint32 I = Section.BaseIndex; I < Section.BaseIndex + Section.NumTriangles * 3; I += 3)
        {
            const auto& A = Vertex(I);
            const auto& B = Vertex(I+1);
            const auto& C = Vertex(I+2);
            const FVector2f P = A.UVs[0] * Size;
            const FVector2f Q = B.UVs[0] * Size;
            const FVector2f R = C.UVs[0] * Size;
            const float Area = (Q-P) ^ (R-P);
            if (FMath::Abs(Area) < UE_SMALL_NUMBER) continue;
            const int32 X0 = FMath::Max(0, FMath::FloorToInt(FMath::Min3(P.X,Q.X,R.X)));
            const int32 Y0 = FMath::Max(0, FMath::FloorToInt(FMath::Min3(P.Y,Q.Y,R.Y)));
            const int32 X1 = FMath::Min(Size, FMath::CeilToInt(FMath::Max3(P.X,Q.X,R.X)));
            const int32 Y1 = FMath::Min(Size, FMath::CeilToInt(FMath::Max3(P.Y,Q.Y,R.Y)));
            for (int32 Y = Y0; Y < Y1; ++Y)
            for (int32 X = X0; X < X1; ++X)
            {
                const FVector2f D = FVector2f(X+0.5f, Y+0.5f) - P;
                const float U = (D ^ (R-P)) / Area;
                const float V = ((Q-P) ^ D) / Area;
                if (U < 0.f || V < 0.f || U + V > 1.f) continue;
                const float Position = A.Position.X*(1.f-U-V) + B.Position.X*U + C.Position.X*V;
                Pixels[Y*Size + X] = EncodeDistance((Position-Center) / Width);
                ++Coverage;
            }
        }
    }
    if (!Coverage) return false;

    // Extend each UV island by four texels so bilinear filtering doesn't reveal its edges.
    for (int32 Pass = 0; Pass < 4; ++Pass)
    {
        TArray<FColor> Previous = Pixels;
        for (int32 I = 0; I < Pixels.Num(); ++I)
        {
            if (Previous[I].A) continue;
            for (int32 Offset : {-Size, Size, -1, 1})
            {
                const int32 J = I + Offset;
                if (!Previous.IsValidIndex(J) || !Previous[J].A) continue;
                if (FMath::Abs(Offset) == 1 && I/Size != J/Size) continue;
                Pixels[I] = Previous[J];
                break;
            }
        }
    }
    for (FColor& Pixel : Pixels) if (!Pixel.A) Pixel = EncodeDistance(0.f);
    return true;
}
}

UTexture2D* MinToon::CreateFaceMask(const FString& Folder, const FString& Name, const USkeletalMesh* Mesh,
                                    int32 Slot, FString& Error)
{
    const int32 Size = Mesh ? 512 : 64;
    TArray<FColor> Pixels;
    Pixels.Init(FColor::Transparent, Size*Size);
    if (Mesh)
    {
        if (!RasterizeFace(Mesh, Slot, Size, Pixels))
        {
            Error = FString::Printf(TEXT("Cannot bake face SDF for %s slot %d. Check LOD 0 and UV0."), *Mesh->GetName(), Slot);
            return nullptr;
        }
    }
    else
    {
        // Editable example for the parent. Non-skin face slots start with strength zero.
        for (int32 I = 0; I < Pixels.Num(); ++I)
            Pixels[I] = EncodeDistance((I % Size + 0.5f) / Size - 0.5f);
    }

    UPackage* Package = CreatePackage(*(Folder / Name));
    auto* Texture = NewObject<UTexture2D>(Package, *Name, RF_Public | RF_Standalone | RF_Transactional);
    Texture->Source.Init(Size, Size, 1, 1, TSF_BGRA8, reinterpret_cast<const uint8*>(Pixels.GetData()));
    Texture->SRGB = false;
    Texture->CompressionSettings = TC_Masks;
    Texture->AddressX = Texture->AddressY = TA_Clamp;
    Texture->PostEditChange();
    FAssetRegistryModule::AssetCreated(Texture);
    Texture->MarkPackageDirty();
    return Texture;
}
