#pragma once

#include "CoreMinimal.h"

class AActor;
class USceneComponent;

namespace GaussianSplatRuntimeImport
{
	/** Creates a transient native Gaussian Splat component. Call on the game thread. */
	GAUSSIANSPLAT_API USceneComponent* Attach(AActor& Owner, USceneComponent* Parent, const FTransform& RelativeTransform,
		TConstArrayView<FVector3f> Positions, TConstArrayView<FQuat4f> Rotations, TConstArrayView<FVector3f> Scales,
		TConstArrayView<float> Opacities, TArray<FVector3f>&& SH, int32 Degree, float UnitsPerMeter, bool bLegacyRdf,
		const FString& ColorSpace, FString& Error);
}