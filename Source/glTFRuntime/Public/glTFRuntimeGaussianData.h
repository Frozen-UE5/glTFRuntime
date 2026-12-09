#pragma once

#include "CoreMinimal.h"

#if ENGINE_MAJOR_VERSION >= 5

class FglTFRuntimeParser;

/** Raw glTF primitive space. SH is point-major, with (SHDegree + 1)^2 RGB coefficients per point. */
struct GLTFRUNTIME_API FglTFRuntimeGaussianData
{
	TArray<FVector3f> Positions;
	TArray<FQuat4f> Rotations;
	TArray<FVector3f> Scales;
	TArray<float> Opacities;
	TArray<FVector3f> SH;
	int32 SHDegree = 0;
	FString ColorSpace;
};

namespace FglTFRuntimeGaussianReader
{
	GLTFRUNTIME_API bool IsGaussianPrimitive(FglTFRuntimeParser& Parser, int32 MeshIndex, int32 PrimitiveIndex);
	GLTFRUNTIME_API bool LoadPrimitive(FglTFRuntimeParser& Parser, int32 MeshIndex, int32 PrimitiveIndex, FglTFRuntimeGaussianData& OutData, FString& Error);
}

#endif
