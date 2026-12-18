#include "SolarFlightScene.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "SpaceSceneActor.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr double EarthRadiusKm = 6371.0;
	constexpr double MoonRadiusKm = 1737.4;
	constexpr double SaturnRadiusKm = 60268.0; // Equatorial radius
	constexpr double SunRadiusKm = 695700.0;
	constexpr double AU = 149597870.7;
	constexpr double SkyDepth = 2500000.0;

	FVector ToWorldAxes(const FVector& Km)
	{
		return FVector(Km.X, -Km.Y, Km.Z);
	}

	double Place(USceneComponent* Mesh, const FVector& Camera, const FVector& OffsetKm, double RadiusKm, double Depth, double Flattening = 1.0)
	{
		const double DistanceKm = OffsetKm.Length();
		const double Scale = Depth / FMath::Max(DistanceKm, 1.0);
		Mesh->SetWorldLocation(Camera + ToWorldAxes(OffsetKm) * Scale);
		Mesh->SetWorldScale3D(FVector(RadiusKm * Scale / 50.0));
		return Scale;
	}

	void BuildEarthMeshes(UProceduralMeshComponent& Earth, UProceduralMeshComponent& Clouds, UProceduralMeshComponent& Air)
	{
		constexpr int32 Longitude = 160, Latitude = 80;
		TArray<FVector> Vertices, Normals;
		TArray<FVector2D> UVs;
		TArray<int32> Indices;
		for (int32 Row = 0; Row <= Latitude; ++Row)
		{
			const double V = static_cast<double>(Row) / Latitude;
			const double Phi = PI * V;
			for (int32 Column = 0; Column <= Longitude; ++Column)
			{
				const double U = static_cast<double>(Column) / Longitude;
				const double Theta = 2.0 * PI * U;
				const FVector Normal(FMath::Sin(Phi) * FMath::Cos(Theta), FMath::Sin(Phi) * FMath::Sin(Theta), FMath::Cos(Phi));
				Vertices.Add(50.0 * Normal);
				Normals.Add(Normal);
				UVs.Add(FVector2D(U, V));
				if (Row < Latitude && Column < Longitude)
				{
					const int32 A = Row * (Longitude + 1) + Column, B = A + Longitude + 1;
					if (Row > 0) Indices.Append({A, A + 1, B});
					if (Row < Latitude - 1) Indices.Append({A + 1, B + 1, B});
				}
			}
		}
		for (UProceduralMeshComponent* Mesh : {&Earth, &Clouds, &Air})
		{
			Mesh->CreateMeshSection_LinearColor(0, Vertices, Indices, Normals, UVs, {}, {}, false);
		}
	}

}

// JPL approximate elements at 2030-01-01 00:00 UTC, J2000 ecliptic, km.
// The Earth–Moon barycenter is used as the center of the simplified Earth region.
const FVector ASolarFlightScene::EarthKm(-26007032, 144786305, -9854);
const FVector ASolarFlightScene::SaturnKm(822906103, 1089018843, -51667819);
const FVector ASolarFlightScene::MarsKm(191291106, -77943291, -6322869);
const FVector ASolarFlightScene::VenusKm(-12834106, 106815466, 2209138);

ASolarFlightScene::ASolarFlightScene()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("SolarRoot"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	const auto AddSphere = [this](FName Name, UMaterialInterface* Material)
	{
		auto* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Mesh->SetupAttachment(RootComponent);
		Mesh->SetStaticMesh(Sphere.Object);
		Mesh->SetMaterial(0, Material);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
		Mesh->bAffectDistanceFieldLighting = false;
		return Mesh;
	};
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> EarthMat(TEXT("/Game/SolarSystem/M_EarthOrbit.M_EarthOrbit"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> MoonMat(TEXT("/Game/SolarSystem/M_Moon.M_Moon"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> SaturnMat(TEXT("/Game/SolarSystem/M_Saturn.M_Saturn"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> MarsMat(TEXT("/Game/SolarSystem/M_Mars.M_Mars"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> VenusMat(TEXT("/Game/SolarSystem/M_Venus.M_Venus"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> SunMat(TEXT("/Game/SolarSystem/M_Sun.M_Sun"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> StarsMat(TEXT("/Game/SolarSystem/M_Stars.M_Stars"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> RingMat(TEXT("/Game/SolarSystem/M_Rings.M_Rings"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> CloudMat(TEXT("/Game/SolarSystem/M_EarthCloudDeck.M_EarthCloudDeck"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> AirMat(TEXT("/Game/SolarSystem/M_EarthAirglow.M_EarthAirglow"));
	const auto EarthLayer = [this](FName Name, UMaterialInterface* Material, int32 TranslucencyPriority)
	{
		auto* Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(Name);
		Mesh->SetupAttachment(RootComponent);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
		Mesh->SetTranslucentSortPriority(TranslucencyPriority);
		Mesh->SetMaterial(0, Material);
		return Mesh;
	};
	Earth = EarthLayer(TEXT("Earth"), EarthMat.Object, 0);
	Clouds = EarthLayer(TEXT("Earth Clouds"), CloudMat.Object, 1);
	Atmosphere = EarthLayer(TEXT("Earth Atmosphere"), AirMat.Object, 2);
	Moon = AddSphere(TEXT("Moon"), MoonMat.Object);
	Saturn = AddSphere(TEXT("Saturn"), SaturnMat.Object);
	Mars = AddSphere(TEXT("Mars"), MarsMat.Object);
	Venus = AddSphere(TEXT("Venus"), VenusMat.Object);
	Sun = AddSphere(TEXT("Sun"), SunMat.Object);
	Stars = AddSphere(TEXT("Star sphere"), StarsMat.Object);
	Stars->SetRelativeScale3D(FVector(SkyDepth / 50.0));
	Rings = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("SaturnRings"));
	Rings->SetupAttachment(RootComponent);
	Rings->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Rings->SetCastShadow(false);
	Rings->SetMaterial(0, RingMat.Object);

	Sunlight = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("SolarLight"));
	Sunlight->SetupAttachment(RootComponent);
	Sunlight->SetMobility(EComponentMobility::Movable);
	Sunlight->SetCastShadows(false);

	Exposure = CreateDefaultSubobject<UPostProcessComponent>(TEXT("SolarExposure"));
	Exposure->SetupAttachment(RootComponent);
	Exposure->bUnbound = true;
	Exposure->Priority = 10.0f;
	auto& Settings = Exposure->Settings;
	Settings.bOverride_AutoExposureMethod = Settings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	Settings.AutoExposureMethod = AEM_Manual;
	Settings.AutoExposureApplyPhysicalCameraExposure = false;
	Settings.bOverride_AutoExposureBias = Settings.bOverride_BloomIntensity = true;
	Settings.AutoExposureBias = -1.0f;
	Settings.BloomIntensity = 0.14f;
	Settings.bOverride_LensFlareIntensity = Settings.bOverride_VignetteIntensity = true;
	Settings.LensFlareIntensity = 0.22f;
	Settings.VignetteIntensity = 0.0f;
	Settings.bOverride_LensFlareBokehSize = Settings.bOverride_LensFlareThreshold = true;
	Settings.LensFlareBokehSize = 2.5f;
	Settings.LensFlareThreshold = 2.0f;
}

void ASolarFlightScene::HideTestScene()
{
	for (TActorIterator<ASpaceSceneActor> Actor(GetWorld()); Actor; ++Actor)
	{
		TArray<USceneComponent*> Components;
		Actor->GetComponents(Components);
		for (USceneComponent* Component : Components)
		{
			TestVisibility.Emplace(Component, Component->IsVisible());
			Component->SetVisibility(false);
		}
	}
}

void ASolarFlightScene::EndPlay(const EEndPlayReason::Type Reason)
{
	for (const auto& Entry : TestVisibility)
	{
		if (USceneComponent* Component = Entry.Key.Get()) Component->SetVisibility(Entry.Value);
	}
	Super::EndPlay(Reason);
}

FVector ASolarFlightScene::CenterFor(ESolarDestination Target, double Time) const
{
	if (Target == ESolarDestination::Saturn) return SaturnKm;
	if (Target == ESolarDestination::Mars) return MarsKm;
	if (Target == ESolarDestination::Venus) return VenusKm;
	return Target == ESolarDestination::Moon ? EarthKm + MoonOffsetKm(Time) : EarthKm;
}

const TCHAR* ASolarFlightScene::DestinationName(ESolarDestination Target)
{
	if (Target == ESolarDestination::Earth) return TEXT("Earth");
	if (Target == ESolarDestination::Moon) return TEXT("Moon");
	if (Target == ESolarDestination::Mars) return TEXT("Mars");
	if (Target == ESolarDestination::Venus) return TEXT("Venus");
	return TEXT("Saturn");
}

double ASolarFlightScene::RadiusKm(ESolarDestination Target)
{
	switch (Target)
	{
		case ESolarDestination::Mars: return 3389.5;
		case ESolarDestination::Venus: return 6051.8;
		case ESolarDestination::Saturn: return SaturnRadiusKm;
		case ESolarDestination::Moon: return MoonRadiusKm;
		default: return EarthRadiusKm;
	}
}

void ASolarFlightScene::Enter(ESolarDestination InDestination, double FlightSeconds)
{
	CurrentDestination = InDestination;
	CurrentTime = FlightSeconds;
	const bool bSaturn = CurrentDestination == ESolarDestination::Saturn;
	const bool bMoon = CurrentDestination == ESolarDestination::Moon;
	const bool bEarthRegion = CurrentDestination == ESolarDestination::Earth || bMoon;
	const FVector Sunward = -CenterKm().GetSafeNormal();
	LocalKm = Sunward * 355000.0;
	if (bSaturn) LocalKm.Z += 120000.0;
	if (CurrentDestination == ESolarDestination::Earth)
	{
		const FVector Side = FVector::CrossProduct(FVector::UpVector, Sunward).GetSafeNormal();
		const FVector Orbit = (0.38 * Sunward + 0.925 * Side).GetSafeNormal();
		LocalKm = Orbit * (EarthRadiusKm + 1600.0);
		const FVector Inward = -Orbit;
		const FVector AlongHorizon = (Sunward - FVector::DotProduct(Sunward, Inward) * Inward).GetSafeNormal();
		const FVector UpAcrossHorizon = FVector::CrossProduct(AlongHorizon, Inward).GetSafeNormal();
		const FVector Offset = (0.76 * AlongHorizon + 0.65 * UpAcrossHorizon).GetSafeNormal();
		ArrivalDirection = ToWorldAxes(0.73 * Inward + 0.68 * Offset);
	}
	if (bMoon)
	{
		// Approach from beyond the Moon, offset toward daylight so Earth clears the lunar limb.
		const FVector AwayFromEarth = MoonOffsetKm(FlightSeconds).GetSafeNormal();
		const FVector SunwardSide = (Sunward - AwayFromEarth * FVector::DotProduct(Sunward, AwayFromEarth)).GetSafeNormal();
		LocalKm = AwayFromEarth * 5000.0 + SunwardSide * 4600.0;
		const FVector TowardEarth = (EarthKm - PositionKm()).GetSafeNormal();
		const FVector TowardMoon = -LocalKm.GetSafeNormal();
		ArrivalDirection = ToWorldAxes((TowardEarth + TowardMoon).GetSafeNormal());
	}
	else if (bSaturn) ArrivalDirection = ToWorldAxes(-LocalKm);
	else if (!bEarthRegion)
	{
		const FVector Side = FVector::CrossProduct(FVector::UpVector, Sunward).GetSafeNormal();
		LocalKm = (Sunward + Side * 0.65).GetSafeNormal() * (RadiusKm(CurrentDestination) + 3500.0);
		ArrivalDirection = ToWorldAxes(-LocalKm).GetSafeNormal();
	}
	const FVector ToSun = -PositionKm();
	Sunlight->SetWorldRotation(ToWorldAxes(-ToSun).Rotation());
	const double DistanceAU = ToSun.Length() / AU;
	Exposure->Settings.LensFlareIntensity = 0.22f * SunFlareScale();
	// Lift outer-system visual exposure gently while preserving darker light than at Earth.
	Sunlight->SetIntensity(3.3 / FMath::Sqrt(FMath::Max(DistanceAU, 0.1)));
	Sunlight->SetLightSourceAngle(FMath::RadiansToDegrees(2.0 * FMath::Asin(SunRadiusKm / ToSun.Length())));
	Earth->SetVisibility(bEarthRegion);
	Clouds->SetVisibility(bEarthRegion);
	Atmosphere->SetVisibility(bEarthRegion);
	if (bEarthRegion)
	{
		if (Earth->GetNumSections() == 0)
		{
			BuildEarthMeshes(*Earth, *Clouds, *Atmosphere);
			for (UProceduralMeshComponent* Mesh : {Earth.Get(), Clouds.Get(), Atmosphere.Get()})
			{
				Mesh->SetWorldRotation(FRotator(23.44, 210.0, 0.0));
				if (auto* Material = Mesh->CreateDynamicMaterialInstance(0)) EarthMaterials.Add(Material);
			}
		}
		const FVector ToSunFromEarth = ToWorldAxes(-EarthKm.GetSafeNormal());
		for (UMaterialInstanceDynamic* Material : EarthMaterials)
		{
			Material->SetVectorParameterValue(TEXT("EarthSunDirection"), FLinearColor(ToSunFromEarth.X, ToSunFromEarth.Y, ToSunFromEarth.Z, 0));
		}
	}
	Moon->SetVisibility(bEarthRegion);
	Mars->SetVisibility(CurrentDestination == ESolarDestination::Mars);
	Venus->SetVisibility(CurrentDestination == ESolarDestination::Venus);
	Saturn->SetVisibility(bSaturn);
	Rings->SetVisibility(bSaturn);
	if (bSaturn && Rings->GetNumSections() == 0)
	{
		constexpr int32 Segments = 192;
		TArray<FVector> Vertices, Normals;
		TArray<FVector2D> UVs;
		TArray<int32> Indices;
		for (int32 Index = 0; Index <= Segments; ++Index)
		{
			const double Angle = 2.0 * PI * Index / Segments;
			const FVector Direction(FMath::Cos(Angle), FMath::Sin(Angle), 0);
			Vertices.Add(Direction * 66900.0);
			Vertices.Add(Direction * 140220.0);
			Normals.Add(FVector::UpVector);
			Normals.Add(FVector::UpVector);
			UVs.Add(FVector2D(0, 0.5));
			UVs.Add(FVector2D(1, 0.5));
			if (Index < Segments)
			{
				const int32 V = Index * 2;
				Indices.Append({V, V + 2, V + 1, V + 1, V + 2, V + 3});
			}
		}
		Rings->CreateMeshSection_LinearColor(0, Vertices, Indices, Normals, UVs, {}, {}, false);
		Rings->SetWorldRotation(FRotator(26.7, 0, 0));
		Saturn->SetWorldRotation(Rings->GetComponentRotation());
	}
}

FVector ASolarFlightScene::MoonOffsetKm(double FlightSeconds) const
{
	const double Angle = 0.7 + (2.0 * PI * FlightSeconds) / (27.321661 * 86400.0);
	return 384400.0 * FVector(FMath::Cos(Angle), FMath::Sin(Angle) * FMath::Cos(FMath::DegreesToRadians(5.145)),
		FMath::Sin(Angle) * FMath::Sin(FMath::DegreesToRadians(5.145)));
}

bool ASolarFlightScene::Move(const FVector& DeltaKm, double FlightSeconds)
{
	CurrentTime = FlightSeconds;
	const FVector Proposed = LocalKm + ToWorldAxes(DeltaKm);
	const bool bSaturn = CurrentDestination == ESolarDestination::Saturn;
	const bool bMoon = CurrentDestination == ESolarDestination::Moon;
	const double Limit = bSaturn ? 650000.0 : bMoon ? 80000.0 : 500000.0;
	const double Minimum = RadiusKm(CurrentDestination) + 250.0;
	if ((Proposed.Length() > Limit && Proposed.Length() > LocalKm.Length()) ||
		(Proposed.Length() < Minimum && Proposed.Length() < LocalKm.Length())) return false;
	if (CurrentDestination == ESolarDestination::Earth)
	{
		const FVector MoonOffset = MoonOffsetKm(FlightSeconds);
		if ((Proposed - MoonOffset).Length() < MoonRadiusKm + 100.0 &&
			(Proposed - MoonOffset).Length() < (LocalKm - MoonOffset).Length()) return false;
	}
	LocalKm = Proposed;
	return true;
}

FVector ASolarFlightScene::ArrivalFacing() const
{
	return ArrivalDirection;
}

double ASolarFlightScene::AltitudeKm() const
{
	return LocalKm.Length() - RadiusKm(CurrentDestination);
}

double ASolarFlightScene::JumpDistanceKm(ESolarDestination Target, double FlightSeconds) const
{
	return (CenterFor(Target, FlightSeconds) - PositionKm()).Length();
}

FVector ASolarFlightScene::BodyLabelPosition(ESolarDestination Target) const
{
	if (Target == ESolarDestination::Moon) return Moon->GetComponentLocation();
	if (Target == ESolarDestination::Mars) return Mars->GetComponentLocation();
	if (Target == ESolarDestination::Venus) return Venus->GetComponentLocation();
	return Target == ESolarDestination::Earth ? Earth->GetComponentLocation() : Saturn->GetComponentLocation();
}

FVector ASolarFlightScene::SunLabelPosition() const
{
	return Sun->GetComponentLocation();
}

double ASolarFlightScene::SunFlareScale() const
{
	// Compress the brightness range so the flare stays visible at Saturn.
	return FMath::Clamp(FMath::Sqrt(AU / FMath::Max(SunDistanceKm(), 1.0)), 0.12, 2.0);
}

double ASolarFlightScene::SunVisibility() const
{
	const FVector Ship = PositionKm();
	const FVector TowardSun = -Ship.GetSafeNormal();
	const double SunRadius = FMath::Asin(SunRadiusKm / Ship.Length());
	const auto Uncovered = [&](const FVector& Center, double BodyRadius)
	{
		const FVector Offset = Center - Ship;
		const double Distance = Offset.Length();
		if (Distance <= BodyRadius || Distance >= Ship.Length()) return 1.0;
		const double Separation = FMath::Acos(FMath::Clamp(FVector::DotProduct(TowardSun, Offset / Distance), -1.0, 1.0));
		const double Radius = FMath::Asin(BodyRadius / Distance);
		if (Separation >= Radius + SunRadius) return 1.0;
		return FMath::SmoothStep(Radius - SunRadius, Radius + SunRadius, Separation);
	};
	if (CurrentDestination != ESolarDestination::Earth && CurrentDestination != ESolarDestination::Moon)
		return Uncovered(CenterKm(), RadiusKm(CurrentDestination));
	return FMath::Min(Uncovered(EarthKm, EarthRadiusKm), Uncovered(CenterFor(ESolarDestination::Moon, CurrentTime), MoonRadiusKm));
}

void ASolarFlightScene::RenderFrom(const FVector& Camera, double FlightSeconds)
{
	CurrentTime = FlightSeconds;
	Stars->SetWorldLocation(Camera);
	const FVector ShipKm = PositionKm();
	const FVector ToSun = -ShipKm;
	Place(Sun, Camera, ToSun, SunRadiusKm, SkyDepth * 0.55);

	if (CurrentDestination == ESolarDestination::Saturn)
	{
		const double Scale = Place(Saturn, Camera, -LocalKm, SaturnRadiusKm, 450000.0, 0.902);
		Rings->SetWorldTransform(FTransform(Rings->GetComponentQuat(), Saturn->GetComponentLocation(), FVector(Scale)));
	}
	else if (CurrentDestination == ESolarDestination::Mars || CurrentDestination == ESolarDestination::Venus)
	{
		Place(CurrentDestination == ESolarDestination::Mars ? Mars.Get() : Venus.Get(), Camera, -LocalKm, RadiusKm(CurrentDestination), 450000.0);
	}
	else
	{
		const FVector ToEarth = EarthKm - ShipKm;
		const FVector ToMoon = EarthKm + MoonOffsetKm(FlightSeconds) - ShipKm;
		// The nearer body must also be nearer in the rendered scene for occultation.
		const bool bEarthCloser = ToEarth.SizeSquared() < ToMoon.SizeSquared();
		const double EarthDepth = bEarthCloser ? 450000.0 : 700000.0;
		Place(Earth, Camera, ToEarth, EarthRadiusKm, EarthDepth);
		Place(Clouds, Camera, ToEarth, EarthRadiusKm + 14.0, EarthDepth);
		Place(Atmosphere, Camera, ToEarth, EarthRadiusKm + 60.0, EarthDepth);
		Place(Moon, Camera, ToMoon, MoonRadiusKm, bEarthCloser ? 700000.0 : 450000.0);
		Moon->SetWorldRotation(ToWorldAxes(-MoonOffsetKm(FlightSeconds)).Rotation());
	}
}
