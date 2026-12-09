#include "Runtime/Launch/Resources/Version.h"
#if WITH_DEV_AUTOMATION_TESTS && ENGINE_MAJOR_VERSION >= 5
#include "glTFRuntimeEditor.h"
#include "glTFRuntimeGaussianData.h"
#include "glTFRuntimeParser.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FglTFRuntimeGaussianAccessorsTest, "glTFRuntime.UnitTests.GaussianSplat.IndexedInterleaved", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FglTFRuntimeGaussianAccessorsTest::RunTest(const FString& Parameters)
{
	glTFRuntime::Tests::FFixture32 Fixture(TEXT("GaussianIndexed.gltf"));
	const auto Parser = FglTFRuntimeParser::FromData(Fixture.Blob.GetData(), Fixture.Blob.Num(), FglTFRuntimeConfig());
	if (!TestTrue(TEXT("Valid parser"), Parser.IsValid())) return false;
	FglTFRuntimeGaussianData Data;
	FString Error;
	if (!TestTrue(TEXT("Indexed primitive decodes"), FglTFRuntimeGaussianReader::LoadPrimitive(*Parser, 0, 0, Data, Error)))
	{
		AddError(Error);
		return false;
	}
	if (!TestEqual(TEXT("Repeated points retained"), Data.Positions.Num(), 3)) return false;
	TestTrue(TEXT("Index order"), Data.Positions[0] == FVector3f(4, 5, 6) && Data.Positions[1] == FVector3f(1, 2, 3) && Data.Positions[2] == Data.Positions[0]);
	TestEqual(TEXT("SNORM quaternion"), Data.Rotations[0].W, 1.f);
	TestEqual(TEXT("UNORM opacity"), Data.Opacities[0], 128.f / 255.f);
	TestEqual(TEXT("UNORM scale"), Data.Scales[0].X, 32768.f / 65535.f);
	TestTrue(TEXT("RGB coefficient"), Data.SH[0] == FVector3f(.4f, .5f, .6f));

	const auto Mesh = Parser->GetJsonObjectFromRootIndex(TEXT("meshes"), 0);
	const auto Primitive = Parser->GetJsonObjectFromIndex(Mesh.ToSharedRef(), TEXT("primitives"), 0);
	Primitive->GetObjectField(TEXT("attributes"))->SetNumberField(TEXT("KHR_gaussian_splatting:SH_DEGREE_1_COEF_0"), 4);
	TestFalse(TEXT("Partial harmonic band rejected"), FglTFRuntimeGaussianReader::LoadPrimitive(*Parser, 0, 0, Data, Error));
	TestEqual(TEXT("Failure preserves prior result"), Data.Positions.Num(), 3);
	TestFalse(TEXT("Error explains failure"), Error.IsEmpty());
	return true;
}

#endif
