#include "glTFRuntimeGaussianData.h"

#if ENGINE_MAJOR_VERSION >= 5

#include "glTFRuntimeParser.h"
#include "Dom/JsonObject.h"

namespace
{
	const TCHAR* const ExtensionName = TEXT("KHR_gaussian_splatting");
	enum class EAttribute { Position, Scale, Opacity, Rotation, SH, Index };

	bool ReadIndex(const FJsonObject& Object, const FString& Name, int32& Index)
	{
		double Value;
		if (!Object.TryGetNumberField(Name, Value) || !FMath::IsFinite(Value) || Value < 0.0 || Value > MAX_int32 || Value != static_cast<int32>(Value))
			return false;
		Index = static_cast<int32>(Value);
		return true;
	}

	TSharedPtr<FJsonObject> GetPrimitive(FglTFRuntimeParser& Parser, int32 MeshIndex, int32 PrimitiveIndex)
	{
		if (MeshIndex < 0 || PrimitiveIndex < 0) return nullptr;
		const TSharedPtr<FJsonObject> Mesh = Parser.GetJsonObjectFromRootIndex(TEXT("meshes"), MeshIndex);
		return Mesh ? Parser.GetJsonObjectFromIndex(Mesh.ToSharedRef(), TEXT("primitives"), PrimitiveIndex) : nullptr;
	}

	const FJsonObject* ObjectField(const FJsonObject* Object, const TCHAR* Key)
	{
		const TSharedPtr<FJsonObject>* Value = nullptr;
		return Object && Object->TryGetObjectField(Key, Value) && Value && Value->IsValid() ? Value->Get() : nullptr;
	}

	bool ValidType(EAttribute Kind, int64 Type, bool Normalized)
	{
		if (Kind == EAttribute::Index) return !Normalized && (Type == 5121 || Type == 5123 || Type == 5125);
		if (Type == 5126) return !Normalized;
		const bool Signed = Type == 5120 || Type == 5122;
		const bool Unsigned = Type == 5121 || Type == 5123;
		if (Kind == EAttribute::Position) return Signed || Unsigned;
		if (Kind == EAttribute::Scale) return Unsigned;
		if (Kind == EAttribute::Rotation) return Signed && Normalized;
		return Kind == EAttribute::Opacity && Unsigned && Normalized;
	}

	template<typename T> T ReadValue(const uint8* Data)
	{
		T Result;
		FMemory::Memcpy(&Result, Data, sizeof(T));
		return Result;
	}

	struct FAttributeView
	{
		FglTFRuntimeBlob Bytes;
		int64 Type = 0, Stride = 0, Elements = 0, ElementSize = 0, Count = 0;
		bool Normalized = false;

		bool Open(FglTFRuntimeParser& Parser, const FJsonObject& Fields, const FString& Name, EAttribute Kind, int32 ExpectedElements, int32 ExpectedCount, FString& Error)
		{
			int32 Id = INDEX_NONE, DeclaredCount = 0;
			const TSharedPtr<FJsonObject> Accessor = ReadIndex(Fields, Name, Id) ? Parser.GetJsonObjectFromRootIndex(TEXT("accessors"), Id) : nullptr;
			FString Shape;
			const TCHAR* ExpectedShape = ExpectedElements == 1 ? TEXT("SCALAR") : (ExpectedElements == 3 ? TEXT("VEC3") : TEXT("VEC4"));
			if (!Accessor || !Accessor->TryGetStringField(TEXT("type"), Shape) || Shape != ExpectedShape || !ReadIndex(*Accessor, TEXT("count"), DeclaredCount)
				|| DeclaredCount <= 0 || (ExpectedCount != INDEX_NONE && ExpectedCount != DeclaredCount))
			{
				Error = FString::Printf(TEXT("Missing or invalid accessor or count for %s."), *Name);
				return false;
			}
			if (!Parser.GetAccessor(Id, Type, Stride, Elements, ElementSize, Count, Normalized, Bytes, nullptr)
				|| Count != DeclaredCount || Elements != ExpectedElements || !ValidType(Kind, Type, Normalized) || !Bytes.Data
				|| Stride < Elements * ElementSize || Bytes.Num < Elements * ElementSize || Count - 1 > (Bytes.Num - Elements * ElementSize) / Stride)
			{
				Error = FString::Printf(TEXT("Invalid type, normalization, stride or byte range for %s."), *Name);
				return false;
			}
			return true;
		}

		double At(int32 Row, int32 Component) const
		{
			const uint8* Value = Bytes.Data + Stride * Row + ElementSize * Component;
			switch (Type)
			{
			case 5120: return Normalized ? FMath::Max(-1.0, ReadValue<int8>(Value) / 127.) : ReadValue<int8>(Value);
			case 5121: return Normalized ? *Value / 255. : *Value;
			case 5122: return Normalized ? FMath::Max(-1.0, ReadValue<int16>(Value) / 32767.) : ReadValue<int16>(Value);
			case 5123: return Normalized ? ReadValue<uint16>(Value) / 65535. : ReadValue<uint16>(Value);
			case 5125: return ReadValue<uint32>(Value);
			default: return ReadValue<float>(Value);
			}
		}

		FVector3f Vector(int32 Row) const
		{
			return FVector3f(static_cast<float>(At(Row, 0)), static_cast<float>(At(Row, 1)), static_cast<float>(At(Row, 2)));
		}
	};

	bool MethodSupported(const FJsonObject& Extension, const TCHAR* Field, const TCHAR* Supported, bool Required)
	{
		FString Value;
		return Extension.HasField(Field) ? Extension.TryGetStringField(Field, Value) && Value == Supported : !Required;
	}

	FString SHKey(int32 Degree, int32 Coefficient)
	{
		return FString::Printf(TEXT("KHR_gaussian_splatting:SH_DEGREE_%d_COEF_%d"), Degree, Coefficient);
	}
}

bool FglTFRuntimeGaussianReader::IsGaussianPrimitive(FglTFRuntimeParser& Parser, int32 MeshIndex, int32 PrimitiveIndex)
{
	const TSharedPtr<FJsonObject> Primitive = GetPrimitive(Parser, MeshIndex, PrimitiveIndex);
	return ObjectField(ObjectField(Primitive.Get(), TEXT("extensions")), ExtensionName) != nullptr;
}

bool FglTFRuntimeGaussianReader::LoadPrimitive(FglTFRuntimeParser& Parser, int32 MeshIndex, int32 PrimitiveIndex, FglTFRuntimeGaussianData& OutData, FString& Error)
{
	Error.Reset();
	const TSharedPtr<FJsonObject> Primitive = GetPrimitive(Parser, MeshIndex, PrimitiveIndex);
	const FJsonObject* Extension = ObjectField(ObjectField(Primitive.Get(), TEXT("extensions")), ExtensionName);
	const FJsonObject* Attributes = ObjectField(Primitive.Get(), TEXT("attributes"));
	int32 Mode;
	if (!Extension || !Attributes || !ReadIndex(*Primitive, TEXT("mode"), Mode) || Mode != 0)
	{
		Error = TEXT("Expected a POINTS primitive with KHR_gaussian_splatting attributes.");
		return false;
	}
	FglTFRuntimeGaussianData Result;
	if (!MethodSupported(*Extension, TEXT("kernel"), TEXT("ellipse"), true) || !MethodSupported(*Extension, TEXT("projection"), TEXT("perspective"), false)
		|| !MethodSupported(*Extension, TEXT("sortingMethod"), TEXT("cameraDistance"), false) || !Extension->TryGetStringField(TEXT("colorSpace"), Result.ColorSpace)
		|| (Result.ColorSpace != TEXT("srgb_rec709_display") && Result.ColorSpace != TEXT("lin_rec709_display")))
	{
		Error = TEXT("Unsupported Gaussian kernel, projection, sorting method or color space.");
		return false;
	}
	TArray<FString> Coefficients;
	bool MissingDegree = false;
	for (int32 Degree = 0; Degree <= 3; ++Degree)
	{
		const int32 Width = 2 * Degree + 1;
		int32 Present = 0;
		for (int32 K = 0; K < Width; ++K) Present += Attributes->HasField(SHKey(Degree, K)) ? 1 : 0;
		if ((Degree == 0 && Present == 0) || (Present > 0 && (Present != Width || MissingDegree)))
		{
			Error = TEXT("Spherical-harmonic bands must be complete and contiguous from degree zero.");
			return false;
		}
		if (Present == 0) { MissingDegree = true; continue; }
		Result.SHDegree = Degree;
		for (int32 K = 0; K < Width; ++K) Coefficients.Add(SHKey(Degree, K));
	}

	FAttributeView Position;
	if (!Position.Open(Parser, *Attributes, TEXT("POSITION"), EAttribute::Position, 3, INDEX_NONE, Error)) return false;
	const int32 SourceCount = static_cast<int32>(Position.Count);
	TArray<int32> Order;
	if (Primitive->HasField(TEXT("indices")))
	{
		FAttributeView Index;
		if (!Index.Open(Parser, *Primitive, TEXT("indices"), EAttribute::Index, 1, INDEX_NONE, Error)) return false;
		if (Index.Count > MAX_int32 / Coefficients.Num()) { Error = TEXT("Gaussian coefficient array exceeds capacity."); return false; }
		Order.Reserve(static_cast<int32>(Index.Count));
		for (int32 I = 0; I < Index.Count; ++I)
		{
			const double Row = Index.At(I, 0);
			if (Row >= SourceCount) { Error = TEXT("Gaussian primitive index is outside its accessor."); return false; }
			Order.Add(static_cast<int32>(Row));
		}
	}
	const int32 Num = Order.IsEmpty() ? SourceCount : Order.Num();
	if (Num > MAX_int32 / Coefficients.Num()) { Error = TEXT("Gaussian coefficient array exceeds capacity."); return false; }
	auto ReadRows = [&](const FString& Key, EAttribute Kind, int32 Size, auto&& SetValue)
	{
		FAttributeView View;
		if (!View.Open(Parser, *Attributes, Key, Kind, Size, SourceCount, Error)) return false;
		for (int32 I = 0; I < Num; ++I)
		{
			if (!SetValue(I, View, Order.IsEmpty() ? I : Order[I]))
			{
				Error = FString::Printf(TEXT("Invalid %s value at splat %d."), *Key, I);
				return false;
			}
		}
		return true;
	};
	Result.Positions.SetNumUninitialized(Num);
	if (!ReadRows(TEXT("POSITION"), EAttribute::Position, 3, [&](int32 I, const FAttributeView& V, int32 Row) {
		Result.Positions[I] = V.Vector(Row); return !Result.Positions[I].ContainsNaN();
	})) return false;
	Result.Scales.SetNumUninitialized(Num);
	if (!ReadRows(TEXT("KHR_gaussian_splatting:SCALE"), EAttribute::Scale, 3, [&](int32 I, const FAttributeView& V, int32 Row) {
		Result.Scales[I] = V.Vector(Row); return !Result.Scales[I].ContainsNaN() && Result.Scales[I].GetMin() >= 0.f;
	})) return false;
	Result.Rotations.SetNumUninitialized(Num);
	if (!ReadRows(TEXT("KHR_gaussian_splatting:ROTATION"), EAttribute::Rotation, 4, [&](int32 I, const FAttributeView& V, int32 Row) {
		FQuat4f Q(static_cast<float>(V.At(Row, 0)), static_cast<float>(V.At(Row, 1)), static_cast<float>(V.At(Row, 2)), static_cast<float>(V.At(Row, 3)));
		if (Q.ContainsNaN() || FMath::Abs(Q.SizeSquared() - 1.f) > 0.03f) return false;
		Result.Rotations[I] = Q.GetNormalized(); return true;
	})) return false;
	Result.Opacities.SetNumUninitialized(Num);
	if (!ReadRows(TEXT("KHR_gaussian_splatting:OPACITY"), EAttribute::Opacity, 1, [&](int32 I, const FAttributeView& V, int32 Row) {
		const float Opacity = static_cast<float>(V.At(Row, 0)); Result.Opacities[I] = Opacity; return Opacity >= 0.f && Opacity <= 1.f;
	})) return false;
	Result.SH.SetNumUninitialized(Num * Coefficients.Num());
	for (int32 K = 0; K < Coefficients.Num(); ++K)
	{
		if (!ReadRows(Coefficients[K], EAttribute::SH, 3, [&](int32 I, const FAttributeView& V, int32 Row) {
			FVector3f& Value = Result.SH[I * Coefficients.Num() + K]; Value = V.Vector(Row); return !Value.ContainsNaN();
		})) return false;
	}
	OutData = MoveTemp(Result);
	return true;
}

#endif
