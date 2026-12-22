#include "MinToonAssets.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "ImageCore.h"
#include "Rendering/SkeletalMeshLODModel.h"
#include "Rendering/SkeletalMeshModel.h"
#include "SkeletalMeshTypes.h"
#include "UObject/Package.h"

namespace
{
uint8 Channel(float Value)
{
    return FMath::RoundToInt(255.f * FMath::Clamp(Value, 0.f, 1.f));
}

// X spans the cheekbones from -1 to 1. Z runs from the chin to the top of the face.
// Each direction gets an independent threshold. The nose casts onto the opposite cheek.
FColor FaceField(float X, float Z)
{
    const float Angle = FMath::Asin(FMath::Clamp(X, -1.f, 1.f)) * UE_INV_PI;
    const auto Bell = [](float T) { return FMath::Exp(-T*T); };
    const float Cheek = 0.052f * Bell((Z-0.29f)*8.f) - 0.043f * Bell((Z-0.48f)*9.f);
    const float Nose = 0.072f * Bell((Z-0.255f)*29.f);
    const float Center = 0.5f + Cheek - 0.052f * Bell(Z*12.f);
    return FColor(Channel(Center + Angle - Nose*Bell((X+0.106f)*3.9f)),
                  Channel(Center - Angle - Nose*Bell((X-0.106f)*3.9f)), 0);
}

struct FLipEdge
{
    FVector3f A, B;
};

// The mouth opening often lies behind the visible lip. Project its stroke
// onto the nearby skin in head space so a stretched UV cannot erase the line.
uint8 LipAlpha(const TArray<FLipEdge>& Lips, const FVector3f& P, float Width)
{
    float Distance = Width;
    for (const FLipEdge& Edge : Lips)
    {
        const FVector3f AB = Edge.B - Edge.A;
        const float T = FMath::Clamp((P.X - Edge.A.X) / AB.X, 0.f, 1.f);
        const FVector3f D = P - (Edge.A + T*AB);
        if (D.Y < -Width*0.01f || D.Y > Width*0.04f) continue;
        Distance = FMath::Min(Distance, FMath::Max(FMath::Abs(D.X), FMath::Abs(D.Z)));
    }
    // A zero alpha denotes unused space until the UV padding pass.
    return FMath::Max<uint8>(1, Channel(FMath::SmoothStep(0.0007f,0.0038f,Distance/Width)));
}

// Count welded edges, not imported vertex indices. Normals and UV splits can
// make a continuous cheek look like two open edges after skeletal mesh import.
void FindLipEdges(const FSkeletalMeshLODModel& LOD, const FSkelMeshSection& Section,
                  const FBox3f& Bounds, TArray<FLipEdge>& Lips)
{
    const FVector3f Center = Bounds.GetCenter();
    const FVector3f Extent = Bounds.GetSize();
    TMap<FVector3f, int32> Welded;
    TArray<int32> Indices;
    for (const FSoftSkinVertex& V : Section.SoftVertices)
        Indices.Add(Welded.FindOrAdd(V.Position, Indices.Num()));
    TMap<FIntPoint, FIntPoint> Open;
    for (uint32 I = Section.BaseIndex; I < Section.BaseIndex + Section.NumTriangles*3; I += 3)
    for (int32 J = 0; J < 3; ++J)
    {
        const int32 A = LOD.IndexBuffer[I+J] - Section.BaseVertexIndex;
        const int32 B = LOD.IndexBuffer[I+(J+1)%3] - Section.BaseVertexIndex;
        const FIntPoint Key(FMath::Min(Indices[A],Indices[B]), FMath::Max(Indices[A],Indices[B]));
        if (FIntPoint* Pair = Open.Find(Key)) Pair->X = INDEX_NONE;
        else Open.Add(Key, FIntPoint(A,B));
    }

    // A closed mouth has two nearly horizontal borders close together at
    // the center. Trace just that narrow strip, never the nose or the jaw.
    struct FSegment { FVector3f Mid; FLipEdge Edge; };
    TArray<FSegment> Segments;
    for (const auto& Pair : Open)
    {
        if (Pair.Value.X == INDEX_NONE) continue;
        const auto& A = Section.SoftVertices[Pair.Value.X];
        const auto& B = Section.SoftVertices[Pair.Value.Y];
        const FVector3f Mid = (A.Position + B.Position)*0.5f;
        const FVector3f Delta = (B.Position - A.Position).GetAbs();
        const float Height = (Mid.Z - Bounds.Min.Z) / Extent.Z;
        if (Height < 0.07f || Height > 0.31f || Mid.Y < Center.Y
            || FMath::Abs(Mid.X - Center.X) > Extent.X * 0.16f
            || Delta.X <= UE_SMALL_NUMBER || Delta.Z > Delta.X * 0.42f
            || Delta.Y > Delta.X || Delta.X > Extent.X * 0.11f) continue;
        Segments.Add({Mid, {A.Position,B.Position}});
    }
    const FVector3f* Anchor = nullptr;
    for (const FSegment& Segment : Segments)
    {
        if (FMath::Abs(Segment.Mid.X-Center.X) > Extent.X*0.04f) continue;
        if (!Anchor || Segment.Mid.Y > Anchor->Y) Anchor = &Segment.Mid;
    }
    if (!Anchor) return;
    float Left = 0.f, Right = 0.f;
    const int32 Start = Lips.Num();
    for (const FSegment& Segment : Segments)
    {
        if (FMath::Abs(Segment.Mid.Z-Anchor->Z) > Extent.X*0.015f ||
            FMath::Abs(Segment.Mid.Y-Anchor->Y) > Extent.X*0.05f) continue;
        Left = FMath::Min(Left, Segment.Mid.X-Center.X);
        Right = FMath::Max(Right, Segment.Mid.X-Center.X);
        Lips.Add(Segment.Edge);
    }
    if (Left > -Extent.X*0.035f || Right < Extent.X*0.035f) Lips.SetNum(Start);
}

TSet<int32> FindEyeBones(const FReferenceSkeleton& Skeleton)
{
    TSet<int32> Bones;
    for (int32 I = 0; I < Skeleton.GetNum(); ++I)
    {
        const FString Name = Skeleton.GetBoneName(I).ToString().ToLower();
        if (Name.EndsWith(TEXT("eye")) || Name.EndsWith(TEXT("eye_l")) ||
            Name.EndsWith(TEXT("eye_r")) || Name.EndsWith(TEXT("目")) ||
            Name.EndsWith(TEXT("眼")) || Name.EndsWith(TEXT("눈"))) Bones.Add(I);
    }
    return Bones;
}

FBox3f FaceBounds(const FSkeletalMeshLODModel& LOD, int32 Slot)
{
    FBox3f Bounds(ForceInit);
    for (const auto& Section : LOD.Sections)
        if (Section.MaterialIndex == Slot)
            for (const auto& V : Section.SoftVertices) Bounds += V.Position;
    if (!Bounds.IsValid) return Bounds;
    // Merged neck and collar geometry must not set the chin height.
    FBox3f Front(ForceInit);
    const float NearFace = Bounds.Max.Y - Bounds.GetSize().Y*0.26f;
    for (const auto& Section : LOD.Sections)
        if (Section.MaterialIndex == Slot)
            for (const auto& V : Section.SoftVertices)
                if (V.Position.Y >= NearFace) Front += V.Position;
    if (Front.IsValid && Front.GetSize().Z > UE_SMALL_NUMBER)
    {
        Bounds.Min.Z = Front.Min.Z;
        Bounds.Max.Z = Front.Max.Z;
    }
    return Bounds;
}

bool RasterizeFace(const USkeletalMesh* Mesh, int32 Slot, int32 Size, TArray<FColor>& Pixels, bool bIris)
{
    const FSkeletalMeshModel* Model = Mesh->GetImportedModel();
    if (!Model || Model->LODModels.IsEmpty()) return false;
    const FSkeletalMeshLODModel& LOD = Model->LODModels[0];
    if (!LOD.NumTexCoords) return false;

    // Some exporters merge eye geometry, face skin and the mouth into one
    // material. Only vertices skinned to eye bones receive iris coordinates.
    const TSet<int32> EyeBones = bIris ? TSet<int32>() : FindEyeBones(Mesh->GetRefSkeleton());
    const auto IsEye = [&](const FSkelMeshSection& Section, const FSoftSkinVertex& V)
    {
        const int32 Bone = V.InfluenceBones[0];
        return bIris || (Section.BoneMap.IsValidIndex(Bone) && EyeBones.Contains(Section.BoneMap[Bone]));
    };
    FBox3f Bounds(ForceInit);
    FBox3f Eyes[] = {FBox3f(ForceInit), FBox3f(ForceInit)};
    for (const FSkelMeshSection& Section : LOD.Sections)
    {
        if (Section.MaterialIndex != Slot) continue;
        for (const FSoftSkinVertex& V : Section.SoftVertices)
        {
            Bounds += V.Position;
            if (IsEye(Section,V)) Eyes[V.Position.X >= 0.f] += V.Position;
        }
    }
    if (!bIris) Bounds = FaceBounds(LOD, Slot);
    if (!Bounds.IsValid) return false;
    const FVector3f Extent = Bounds.GetSize();
    if (Extent.X < UE_SMALL_NUMBER || Extent.Z < UE_SMALL_NUMBER) return false;
    const bool bPair = Eyes[0].IsValid && Eyes[1].IsValid && Eyes[1].Min.X - Eyes[0].Max.X > Extent.X * 0.1f;
    TArray<FLipEdge> Lips;
    FBox3f Mouth(ForceInit);
    const float Width = FMath::Min(Extent.X,Extent.Z);
    const auto Encode = [&](const FVector3f& Position, bool bEye)
    {
        // RG hold the two shadow thresholds for skin, or XY within an iris.
        // Blue marks the iris, alpha holds the inverted mouth stroke.
        if (!bEye)
        {
            FColor Color = FaceField(2.f * (Position.X - Bounds.GetCenter().X) / Width, (Position.Z - Bounds.Min.Z) / Extent.Z);
            if (Mouth.IsValid && Mouth.IsInside(Position))
                Color.A = LipAlpha(Lips,Position,Width);
            return Color;
        }
        const FBox3f& Eye = bPair ? Eyes[Position.X >= 0.f] : Bounds;
        const FVector3f P = Position - Eye.Min;
        return FColor(Channel(P.X / FMath::Max(Eye.GetSize().X, UE_SMALL_NUMBER)),
                      Channel(P.Z / FMath::Max(Eye.GetSize().Z, UE_SMALL_NUMBER)), 255);
    };
    int32 Coverage = 0;
    for (const FSkelMeshSection& Section : LOD.Sections)
    {
        if (Section.MaterialIndex != Slot || Section.SoftVertices.IsEmpty()) continue;
        auto Vertex = [&](uint32 Index) -> const FSoftSkinVertex&
        {
            return Section.SoftVertices[LOD.IndexBuffer[Index] - Section.BaseVertexIndex];
        };
        if (!bIris)
        {
            Lips.Reset();
            Mouth.Init();
            FindLipEdges(LOD, Section, Bounds, Lips);
            for (const auto& Edge : Lips) { Mouth += Edge.A; Mouth += Edge.B; }
            if (Mouth.IsValid) Mouth = Mouth.ExpandBy(Width*0.04f);
        }
        for (uint32 I = Section.BaseIndex; I < Section.BaseIndex + Section.NumTriangles * 3; I += 3)
        {
            const auto& A = Vertex(I);
            const auto& B = Vertex(I+1);
            const auto& C = Vertex(I+2);
            const bool bEye = bIris || (bPair && IsEye(Section,A) && IsEye(Section,B) && IsEye(Section,C));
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
                Pixels[Y*Size + X] = Encode(A.Position*(1.f-U-V) + B.Position*U + C.Position*V, bEye);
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
    for (FColor& Pixel : Pixels) if (!Pixel.A) Pixel = FColor(128,128,0);
    return true;
}
}

FVector2f MinToon::EyeShadowLimits(const USkeletalMesh* Mesh, int32 FaceSlot, const TSet<int32>& EyeSlots, UTexture2D* Authored)
{
    const FSkeletalMeshModel* Model = Mesh->GetImportedModel();
    if (!Model || Model->LODModels.IsEmpty()) return FVector2f::ZeroVector;
    const FSkeletalMeshLODModel& LOD = Model->LODModels[0];
    const TSet<int32> Bones = FindEyeBones(Mesh->GetRefSkeleton());
    const auto IsEye = [&](const FSkelMeshSection& Section, const FSoftSkinVertex& V)
    {
        if (!EyeSlots.IsEmpty()) return EyeSlots.Contains(Section.MaterialIndex);
        const int32 Bone = V.InfluenceBones[0];
        return Section.MaterialIndex == FaceSlot && Section.BoneMap.IsValidIndex(Bone) && Bones.Contains(Section.BoneMap[Bone]);
    };
    const auto Fold = [](const FVector3f& P) { return FVector3f(FMath::Abs(P.X), P.Y, P.Z); };
    FBox3f Eye(ForceInit);
    for (const auto& Section : LOD.Sections)
        for (const auto& V : Section.SoftVertices)
            if (IsEye(Section, V)) Eye += Fold(V.Position);
    const FBox3f Face = FaceBounds(LOD, FaceSlot);
    if (!Eye.IsValid || !Face.IsValid) return FVector2f::ZeroVector;

    FImage Image;
    if (Authored)
    {
        if (!Authored->Source.GetMipImage(Image, 0)) return FVector2f::ZeroVector;
        // Keep the stored bytes. The shader undoes the sRGB decode of these maps as well.
        Image.ChangeFormat(ERawImageFormat::BGRA8, Image.GammaSpace);
    }
    // The lid and socket above the pupil. Painted cheek highlights start below the eye.
    const FVector3f Size = Eye.GetSize();
    const FBox3f Socket(FVector3f(Eye.Min.X - Size.X*0.2f, Eye.Min.Y - Size.X*0.5f, Eye.GetCenter().Z),
                        FVector3f(Eye.Max.X + Size.X*0.2f, Eye.Max.Y + Size.X*0.5f, Eye.Max.Z + Size.Z*0.5f));
    const float Width = FMath::Min(Face.GetSize().X, Face.GetSize().Z);
    TArray<float> Near, Far;
    for (const auto& Section : LOD.Sections)
    {
        if (Section.MaterialIndex != FaceSlot) continue;
        for (const auto& V : Section.SoftVertices)
        {
            if (IsEye(Section, V) || !Socket.IsInside(Fold(V.Position))) continue;
            FColor C = FaceField(2.f * (V.Position.X - Face.GetCenter().X) / Width,
                                 (V.Position.Z - Face.Min.Z) / Face.GetSize().Z);
            if (Authored)
            {
                const int32 X = FMath::Clamp(FMath::FloorToInt(FMath::Frac(V.UVs[0].X) * Image.SizeX), 0, Image.SizeX-1);
                const int32 Y = FMath::Clamp(FMath::FloorToInt(FMath::Frac(V.UVs[0].Y) * Image.SizeY), 0, Image.SizeY-1);
                C = Image.AsBGRA8()[int64(Y)*Image.SizeX + X];
            }
            FVector2f Limit(C.R / 255.f, C.G / 255.f);
            if (Authored && Authored->SRGB) Limit = FVector2f(0.5f + 0.5f*(Limit.X-Limit.Y), 0.5f + 0.5f*(Limit.Y-Limit.X));
            Near.Add(V.Position.X >= 0.f ? Limit.X : Limit.Y);
            Far.Add(V.Position.X >= 0.f ? Limit.Y : Limit.X);
        }
    }
    if (Near.IsEmpty()) return FVector2f::ZeroVector;
    Near.Sort();
    Far.Sort();
    return FVector2f(Near[Near.Num()/2], Far[Far.Num()/2]);
}

UTexture2D* MinToon::CreateFaceMask(const FString& Folder, const FString& Name, const USkeletalMesh* Mesh,
                                    int32 Slot, FString& Error, bool bIris)
{
    const int32 Size = Mesh ? 1024 : 64;
    TArray<FColor> Pixels;
    Pixels.Init(FColor::Transparent, Size*Size);
    if (Mesh)
    {
        if (!RasterizeFace(Mesh, Slot, Size, Pixels, bIris))
        {
            Error = FString::Printf(TEXT("Cannot bake face or iris mask for %s slot %d. Check LOD 0 and UV0."), *Mesh->GetName(), Slot);
            return nullptr;
        }
    }
    else
    {
        // Editable example for the parent. Non-skin face slots start with strength zero.
        for (int32 I = 0; I < Pixels.Num(); ++I)
            Pixels[I] = FaceField((I % Size + 0.5f) * 2.f / Size - 1.f, 1.f - (I / Size + 0.5f) / Size);
    }

    UPackage* Package = CreatePackage(*(Folder / Name));
    auto* Texture = NewObject<UTexture2D>(Package, *Name, RF_Public | RF_Standalone | RF_Transactional);
    Texture->Source.Init(Size, Size, 1, 1, TSF_BGRA8, reinterpret_cast<const uint8*>(Pixels.GetData()));
    Texture->SRGB = false;
    Texture->CompressionSettings = TC_Masks;
    // Block compression quantizes small eye coordinates and bends the reflection.
    Texture->CompressionNone = Mesh != nullptr;
    Texture->AddressX = Texture->AddressY = TA_Clamp;
    Texture->PostEditChange();
    FAssetRegistryModule::AssetCreated(Texture);
    Texture->MarkPackageDirty();
    return Texture;
}
