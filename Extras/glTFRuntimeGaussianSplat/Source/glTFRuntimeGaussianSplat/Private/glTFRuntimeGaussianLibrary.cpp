#include "glTFRuntimeGaussianLibrary.h"
#include "glTFRuntimeAsset.h"
#include "glTFRuntimeGaussianData.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"
#include "Modules/ModuleManager.h"

#if __has_include("GaussianSplatRuntimeImport.h")
#include "GaussianSplatRuntimeImport.h"
#define GLTF_HAS_SPLAT_FACTORY 1
#else
#define GLTF_HAS_SPLAT_FACTORY 0
#endif

IMPLEMENT_MODULE(FDefaultModuleImpl, glTFRuntimeGaussianSplat)

FglTFRuntimeConfig UglTFRuntimeGaussianLibrary::MakeGaussianSplatConfig(bool bMatchImportedPly, float UnitsPerMeter)
{
	FglTFRuntimeConfig Config;
	Config.SceneScale = UnitsPerMeter;
	if (bMatchImportedPly)
	{
		Config.TransformBaseType = EglTFRuntimeTransformBaseType::BasisMatrix;
		Config.BasisVectorMatrix.XAxis = FVector(0, 0, 1);
		Config.BasisVectorMatrix.YAxis = FVector(1, 0, 0);
		Config.BasisVectorMatrix.ZAxis = FVector(0, -1, 0);
		Config.BasisVectorMatrix.Origin = FVector::ZeroVector;
	}
	return Config;
}

TArray<int32> UglTFRuntimeGaussianLibrary::GetGaussianSplatPrimitiveIndices(UglTFRuntimeAsset* Asset, int32 MeshIndex)
{
	TArray<int32> Indices;
	const auto Parser = IsValid(Asset) ? Asset->GetParser() : nullptr;
	if (!Parser || MeshIndex < 0) return Indices;
	const auto Mesh = Parser->GetJsonObjectFromRootIndex(TEXT("meshes"), MeshIndex);
	const TArray<TSharedPtr<FJsonValue>>* Primitives = nullptr;
	if (Mesh && Mesh->TryGetArrayField(TEXT("primitives"), Primitives))
	{
		for (int32 I = 0; I < Primitives->Num(); ++I)
			if (FglTFRuntimeGaussianReader::IsGaussianPrimitive(*Parser, MeshIndex, I)) Indices.Add(I);
	}
	return Indices;
}

USceneComponent* UglTFRuntimeGaussianLibrary::LoadGaussianSplatNode(UglTFRuntimeAsset* Asset, AActor* Owner, USceneComponent* Parent, int32 NodeIndex, int32 PrimitiveIndex, FString& Error)
{
	Error.Reset();
#if !GLTF_HAS_SPLAT_FACTORY
	Error = TEXT("Install the UE 5.9 GaussianSplat runtime-import bridge and rebuild this module.");
	return nullptr;
#else
	const auto Parser = IsValid(Asset) ? Asset->GetParser() : nullptr;
	if (!IsInGameThread() || !Parser || !IsValid(Owner) || NodeIndex < 0 || (Parent && (!IsValid(Parent) || Parent->GetOwner() != Owner)))
	{
		Error = TEXT("Load on the game thread with a valid asset, owner and optional parent belonging to that owner.");
		return nullptr;
	}
	const float UnitsPerMeter = Parser->GetSceneScale();
	const FVector SourceX = Parser->TransformVector(FVector(1, 0, 0));
	const FVector SourceY = Parser->TransformVector(FVector(0, 1, 0));
	const FVector SourceZ = Parser->TransformVector(FVector(0, 0, 1));
	const bool Legacy = SourceY.Equals(FVector(0, 0, -1)) && SourceZ.Equals(FVector(1, 0, 0));
	const bool Standard = SourceY.Equals(FVector(0, 0, 1)) && SourceZ.Equals(FVector(-1, 0, 0));
	if ((!Legacy && !Standard) || !SourceX.Equals(FVector(0, 1, 0)) || !Parser->TransformPosition(FVector::ZeroVector).IsNearlyZero() || !FMath::IsFinite(UnitsPerMeter) || UnitsPerMeter <= 0.f)
	{
		Error = TEXT("Use Make Gaussian Splat Config with a positive scale before loading the glTF asset.");
		return nullptr;
	}
	FMatrix NodeMatrix = FMatrix::Identity;
	int32 MeshIndex = INDEX_NONE;
	TSet<int32> Visited;
	for (int32 Current = NodeIndex; Current != INDEX_NONE;)
	{
		FglTFRuntimeNode Node;
		if (Visited.Contains(Current) || !Parser->LoadNode(Current, Node))
		{
			Error = TEXT("Invalid glTF node or cyclic parent hierarchy.");
			return nullptr;
		}
		if (Current == NodeIndex) MeshIndex = Node.MeshIndex;
		Visited.Add(Current);
		NodeMatrix *= Node.Transform.ToMatrixWithScale();
		Current = Node.ParentIndex;
	}
	if (NodeMatrix.ContainsNaN() || NodeMatrix.Determinant() <= 0.)
	{
		Error = TEXT("The Gaussian node has an invalid or mirrored scene transform.");
		return nullptr;
	}
	const FTransform Placement(NodeMatrix);
	if (!Placement.ToMatrixWithScale().Equals(NodeMatrix, 1.e-4))
	{
		Error = TEXT("The Gaussian node hierarchy contains shear that cannot be represented by a scene component.");
		return nullptr;
	}
	FglTFRuntimeGaussianData Data;
	if (!FglTFRuntimeGaussianReader::LoadPrimitive(*Parser, MeshIndex, PrimitiveIndex, Data, Error)) return nullptr;
	if (!Parent) Parent = Owner->GetRootComponent();
	return GaussianSplatRuntimeImport::Attach(*Owner, Parent, Placement, Data.Positions, Data.Rotations, Data.Scales, Data.Opacities, MoveTemp(Data.SH), Data.SHDegree, UnitsPerMeter, Legacy, Data.ColorSpace, Error);
#endif
}
