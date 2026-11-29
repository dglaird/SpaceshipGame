#include "SpaceSceneActor.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/Material.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	const FVector MainPlanetLocation(18000.0f, 1500.0f, 0.0f);
	// Directional lights are infinitely distant. This point defines the direction
	// the sun rays travel; it is not a visible sun mesh or a placed light position.
	const FVector SunDirectionPoint(34000.0f, -6000.0f, 8200.0f);

	void Tint(UStaticMeshComponent* Component, const FLinearColor& Color, float EmissiveStrength = 0.25f)
	{
		if (!Component) return;
		UMaterialInterface* Parent = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (!Parent) Parent = UMaterial::GetDefaultMaterial(MD_Surface);
		UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Parent, Component);
		Material->SetVectorParameterValue(TEXT("Color"), Color);
		Material->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Material->SetVectorParameterValue(TEXT("EmissiveColor"), Color * EmissiveStrength);
		Component->SetMaterial(0, Material);
	}
}

ASpaceSceneActor::ASpaceSceneActor()
{
	PrimaryActorTick.bCanEverTick = false;
	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);
	KeyLight = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("KeyLight"));
	KeyLight->SetupAttachment(SceneRoot);
	KeyLight->SetMobility(EComponentMobility::Movable);
	// DirectionalLight emits along its local +X axis. Point its rays from the
	// tutorial-style sun direction toward the planet and let SkyAtmosphere draw
	// the native sun disk from that same light.
	KeyLight->SetRelativeRotation((MainPlanetLocation - SunDirectionPoint).Rotation());
	KeyLight->SetIntensity(18000.0f);
	KeyLight->SetAtmosphereSunLight(true);
	KeyLight->SetAtmosphereSunLightIndex(0);
	KeyLight->SetLightSourceAngle(0.5357f);

	SkyAtmosphere = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("SkyAtmosphere"));
	SkyAtmosphere->SetupAttachment(SceneRoot);
	SkyAtmosphere->SetMobility(EComponentMobility::Movable);
	// Keep deep space dark. The directional light still supplies its native sun
	// disk; the planet's close-range atmospheric rim will be built in the tutorial.
	SkyAtmosphere->SetRayleighScatteringScale(0.0f);
	SkyAtmosphere->SetMieScatteringScale(0.0f);
	SkyAtmosphere->SetMultiScatteringFactor(0.0f);

	FillLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("FillLight"));
	FillLight->SetupAttachment(SceneRoot);
	FillLight->SetMobility(EComponentMobility::Movable);
	FillLight->SetIntensity(0.12f);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (SphereMesh.Succeeded())
	{
		StarField = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("StarField"));
		StarField->SetupAttachment(SceneRoot);
		StarField->SetStaticMesh(SphereMesh.Object);
		StarField->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		StarField->SetCastShadow(false);

		BluePlanet = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BluePlanet"));
		BluePlanet->SetupAttachment(SceneRoot);
		BluePlanet->SetStaticMesh(SphereMesh.Object);
		BluePlanet->SetRelativeLocation(MainPlanetLocation);
		BluePlanet->SetRelativeScale3D(FVector(52.0f));
		BluePlanet->SetCollisionEnabled(ECollisionEnabled::NoCollision);

		GoldPlanet = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GoldPlanet"));
		GoldPlanet->SetupAttachment(SceneRoot);
		GoldPlanet->SetStaticMesh(SphereMesh.Object);
		GoldPlanet->SetRelativeLocation(FVector(42000.0f, 15000.0f, -8500.0f));
		GoldPlanet->SetRelativeScale3D(FVector(34.0f));
		GoldPlanet->SetCollisionEnabled(ECollisionEnabled::NoCollision);

		// Keep the second planet out of the initial composition while the tutorial
		// focuses on one planet and its atmosphere. It can be enabled later in C++.
		GoldPlanet->SetVisibility(false, true);
		GoldPlanet->SetHiddenInGame(true);
	}
	if (CubeMesh.Succeeded())
	{
		NavigationBeacon = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("NavigationBeacon"));
		NavigationBeacon->SetupAttachment(SceneRoot);
		NavigationBeacon->SetStaticMesh(CubeMesh.Object);
		NavigationBeacon->SetRelativeLocation(FVector(3600.0f, 0.0f, 160.0f));
		// This oversized marker obscured the planet in the editor view. Keep the
		// component as a future navigation placeholder, but hide it for this tutorial.
		NavigationBeacon->SetRelativeScale3D(FVector(0.8f));
		NavigationBeacon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		NavigationBeacon->SetVisibility(false, true);
		NavigationBeacon->SetHiddenInGame(true);
	}

	(void)SphereMesh;
	(void)CubeMesh;
}


void ASpaceSceneActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Tint(BluePlanet, FLinearColor(0.035f, 0.20f, 0.62f), 0.015f);
	Tint(GoldPlanet, FLinearColor(0.85f, 0.39f, 0.08f), 0.02f);
	Tint(NavigationBeacon, FLinearColor(0.04f, 0.8f, 0.95f));
	if (StarField)
	{
		UMaterialInterface* Parent = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (!Parent) Parent = UMaterial::GetDefaultMaterial(MD_Surface);
		UMaterialInstanceDynamic* StarMaterial = UMaterialInstanceDynamic::Create(Parent, StarField);
		StarMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.75f, 0.88f, 1.0f));
		StarMaterial->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor(0.75f, 0.88f, 1.0f));
		StarMaterial->SetVectorParameterValue(TEXT("EmissiveColor"), FLinearColor(0.75f, 0.88f, 1.0f));
		StarField->SetMaterial(0, StarMaterial);
		StarField->ClearInstances();
		FRandomStream Random(84027);
		for (int32 Index = 0; Index < 900; ++Index)
		{
			const FVector Direction = Random.VRand();
			// Keep ordinary stars far enough away that the slow cockpit drift feels calm.
			const float Distance = Random.FRandRange(22000.0f, 100000.0f);
			const float Size = Random.FRandRange(0.04f, 0.11f);
			const FTransform StarTransform(FRotator::ZeroRotator, Direction * Distance, FVector(Size));
			StarField->AddInstance(StarTransform);
		}
	}
}
