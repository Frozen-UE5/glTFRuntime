#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "glTFRuntimeParser.h"
#include "glTFRuntimeGaussianLibrary.generated.h"

class UglTFRuntimeAsset;
class USceneComponent;

UCLASS()
class GLTFRUNTIMEGAUSSIANSPLAT_API UglTFRuntimeGaussianLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Use true when the GLB keeps the PLY coordinates of an existing UE RH_RDF splat. */
	UFUNCTION(BlueprintPure, Category = "glTFRuntime|Gaussian Splat")
	static FglTFRuntimeConfig MakeGaussianSplatConfig(bool bMatchImportedPly = false, float UnitsPerMeter = 100.f);

	UFUNCTION(BlueprintPure, Category = "glTFRuntime|Gaussian Splat")
	static TArray<int32> GetGaussianSplatPrimitiveIndices(UglTFRuntimeAsset* Asset, int32 MeshIndex);

	/** Parent is the placement of the whole glTF scene. Node ancestors are applied once. */
	UFUNCTION(BlueprintCallable, Category = "glTFRuntime|Gaussian Splat")
	static USceneComponent* LoadGaussianSplatNode(UglTFRuntimeAsset* Asset, AActor* Owner, USceneComponent* Parent, int32 NodeIndex, int32 PrimitiveIndex, FString& Error);
};
