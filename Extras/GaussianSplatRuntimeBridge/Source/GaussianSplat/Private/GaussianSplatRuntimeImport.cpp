#include "GaussianSplatRuntimeImport.h"

#include "GaussianSplat.h"
#include "GaussianSplatBuilder.h"
#include "GaussianSplatComponent.h"
#include "GameFramework/Actor.h"

struct FGaussianSplatRuntimeAssetFactory
{
	static UGaussianSplat* Create(UObject& Outer, FGaussianSplatFormatFloat& Data, const FBox3f& Bounds, bool bLegacyRdf)
	{
		UGaussianSplat* Result = NewObject<UGaussianSplat>(&Outer, NAME_None, RF_Transient);
		Result->NumSplats = Data.NumSplats;
		Result->SHDegree = Data.SHDegree;
		Result->Bounds = Bounds;
		Result->SHCoordinateSpace = bLegacyRdf ? EGaussianSplatCoordinateSpace::RH_RDF : EGaussianSplatCoordinateSpace::RH_RUB;
		Result->RuntimeDataStruct.InitializeAs<FGaussianSplatFormatFloat>();
		FGaussianSplatFormatFloat& Stored = Result->RuntimeDataStruct.Get<FGaussianSplatFormatFloat>();
		Stored.NumSplats = Data.NumSplats;
		Stored.SHDegree = Data.SHDegree;
		Stored.BaseData = MoveTemp(Data.BaseData);
		Stored.SHData = MoveTemp(Data.SHData);
		Stored.Clusters = MoveTemp(Data.Clusters);
		return Result;
	}
};

namespace
{
	float LinearDCToSrgbDC(float Coefficient)
	{
		constexpr float SH0 = 0.28209479177387814f;
		const float Value = FMath::Max(0.f, 0.5f + SH0 * Coefficient);
		const float Srgb = Value <= 0.0031308f ? 12.92f * Value : 1.055f * FMath::Pow(Value, 1.f / 2.4f) - 0.055f;
		return (Srgb - 0.5f) / SH0;
	}
}

USceneComponent* GaussianSplatRuntimeImport::Attach(AActor& Owner, USceneComponent* Parent, const FTransform& RelativeTransform,
	TConstArrayView<FVector3f> Positions, TConstArrayView<FQuat4f> Rotations, TConstArrayView<FVector3f> Scales,
	TConstArrayView<float> Opacities, TArray<FVector3f>&& SH, int32 Degree, float UnitsPerMeter, bool bLegacyRdf,
	const FString& ColorSpace, FString& Error)
{
	Error.Reset();
	const int32 Count = Positions.Num();
	if (!IsInGameThread() || !IsValid(&Owner) || !Owner.GetWorld() || Owner.IsActorBeingDestroyed() ||
		(Parent && (!IsValid(Parent) || Parent->GetWorld() != Owner.GetWorld())) || !RelativeTransform.IsValid())
	{
		Error = TEXT("A valid actor, matching world and finite transform are required on the game thread.");
		return nullptr;
	}
	const bool bLinear = ColorSpace == TEXT("lin_rec709_display");
	if ((ColorSpace != TEXT("srgb_rec709_display") && !bLinear) || (bLinear && Degree > 0))
	{
		Error = TEXT("The native renderer accepts sRGB SH degrees 0-3 and linear Rec.709 degree 0.");
		return nullptr;
	}
	if (Count <= 0 || Degree < 0 || Degree > 3 || !FMath::IsFinite(UnitsPerMeter) || UnitsPerMeter <= 0 ||
		Rotations.Num() != Count || Scales.Num() != Count || Opacities.Num() != Count)
	{
		Error = TEXT("Invalid Gaussian count, units, SH degree or attribute lengths.");
		return nullptr;
	}
	const int32 Dimension = (Degree + 1) * (Degree + 1);
	if (int64(Count) * Dimension != SH.Num() || int64(Count) > FGaussianSplatBuilder::GetMaxSplatCount(Dimension, false))
	{
		Error = TEXT("SH array length or native GPU buffer limit exceeded.");
		return nullptr;
	}

	FGaussianSplatFormatFloat Data;
	Data.NumSplats = Count;
	Data.SHDegree = Degree;
	Data.BaseData.SetNumUninitialized(Count);
	FBox3f Bounds(ForceInit);
	constexpr int32 GroupSize = 256;
	Data.Clusters.Reserve(FMath::DivideAndRoundUp(Count, GroupSize));
	const float Sign = bLegacyRdf ? 1.f : -1.f;
	for (int32 Offset = 0; Offset < Count; Offset += GroupSize)
	{
		FBox3f ClusterBounds(ForceInit);
		const int32 End = FMath::Min(Count, Offset + GroupSize);
		for (int32 I = Offset; I < End; ++I)
		{
			const FVector3f& P = Positions[I];
			const FVector3f& S = Scales[I];
			const FQuat4f& Q = Rotations[I];
			const float Opacity = Opacities[I];
			if (P.ContainsNaN() || S.ContainsNaN() || S.GetMin() < 0 || Q.ContainsNaN() || !Q.IsNormalized() ||
				!FMath::IsFinite(Opacity) || Opacity < 0.f || Opacity > 1.f)
			{
				Error = FString::Printf(TEXT("Invalid Gaussian geometry at index %d."), I);
				return nullptr;
			}
			auto& Out = Data.BaseData[I];
			Out = {};
			Out.Position = FVector3f(Sign * P.Z, P.X, -Sign * P.Y) * UnitsPerMeter;
			Out.Scale = FVector3f(S.Z, S.X, S.Y) * UnitsPerMeter;
			Out.Rotation = FQuat4f(Sign * Q.Z, Q.X, -Sign * Q.Y, -Q.W);
			Out.Opacity = Opacity;
			const FVector3f Extent(Out.Scale.GetMax() * GaussianSplatCommon::SplatBoundsScale);
			const FVector3f Min = Out.Position - Extent;
			const FVector3f Max = Out.Position + Extent;
			if (Min.ContainsNaN() || Max.ContainsNaN())
			{
				Error = FString::Printf(TEXT("Gaussian bounds overflow at index %d."), I);
				return nullptr;
			}
			ClusterBounds += Min;
			ClusterBounds += Max;
		}
		FGaussianSplatCluster& Cluster = Data.Clusters.AddZeroed_GetRef();
		Cluster.BoundsMin = ClusterBounds.Min;
		Cluster.BoundsMax = ClusterBounds.Max;
		Cluster.SplatOffset = uint32(Offset);
		Cluster.SplatCount = uint32(End - Offset);
		Cluster.ParentIndex = MAX_uint32;
		Bounds += ClusterBounds;
	}

	for (FVector3f& Coefficient : SH)
	{
		if (Coefficient.ContainsNaN())
		{
			Error = TEXT("Non-finite spherical harmonic coefficient.");
			return nullptr;
		}
		if (bLinear)
		{
			Coefficient = FVector3f(LinearDCToSrgbDC(Coefficient.X), LinearDCToSrgbDC(Coefficient.Y), LinearDCToSrgbDC(Coefficient.Z));
		}
	}
	Data.SHData = MoveTemp(SH);
	UGaussianSplatComponent* Component = NewObject<UGaussianSplatComponent>(&Owner, NAME_None, RF_Transient);
	Component->Asset = FGaussianSplatRuntimeAssetFactory::Create(*Component, Data, Bounds, bLegacyRdf);
	Owner.AddInstanceComponent(Component);
	USceneComponent* AttachParent = Parent ? Parent : Owner.GetRootComponent();
	if (AttachParent)
	{
		Component->SetupAttachment(AttachParent);
	}
	else
	{
		Owner.SetRootComponent(Component);
	}
	Component->SetRelativeTransform(RelativeTransform);
	Component->RegisterComponent();
	return Component;
}