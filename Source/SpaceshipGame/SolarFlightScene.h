#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SolarFlightScene.generated.h"

class UDirectionalLightComponent;
class UPostProcessComponent;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class UStaticMeshComponent;
class ASpaceSceneActor;

enum class ESolarDestination : uint8 { Earth, Saturn, Moon, Mars, Venus, Count };

UCLASS()
class ASolarFlightScene : public AActor
{
	GENERATED_BODY()
public:
	ASolarFlightScene();
	void Enter(ESolarDestination InDestination, double FlightSeconds);
	bool Move(const FVector& DeltaKm, double FlightSeconds);
	void RenderFrom(const FVector& ViewOrigin, double FlightSeconds);
	void HideTestScene();
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	FVector ArrivalFacing() const;
	FVector PositionKm() const { return CenterKm() + LocalKm; }
	double AltitudeKm() const;
	double SunDistanceKm() const { return PositionKm().Length(); }
	double JumpDistanceKm(ESolarDestination Target, double FlightSeconds) const;
	ESolarDestination Destination() const { return CurrentDestination; }
	static const TCHAR* DestinationName(ESolarDestination Target);
	FVector BodyPositionKm(ESolarDestination Target) const { return CenterFor(Target, CurrentTime); }
	FVector BodyLabelPosition(ESolarDestination Target) const;
	FVector SunLabelPosition() const;
	double SunVisibility() const;
	double SunFlareScale() const;
	static const FVector EarthKm;
	static const FVector SaturnKm;
	static const FVector MarsKm;
	static const FVector VenusKm;
	static double RadiusKm(ESolarDestination Target);

private:
	FVector CenterKm() const { return CenterFor(CurrentDestination, CurrentTime); }
	FVector CenterFor(ESolarDestination Target, double Time) const;
	FVector MoonOffsetKm(double FlightSeconds) const;
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Earth;
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Clouds;
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Atmosphere;
	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> EarthMaterials;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Moon;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Saturn;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Mars;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Venus;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Sun;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Stars;
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Rings;
	UPROPERTY()
	TObjectPtr<UDirectionalLightComponent> Sunlight;
	UPROPERTY()
	TObjectPtr<UPostProcessComponent> Exposure;
	TArray<TPair<TWeakObjectPtr<USceneComponent>, bool>> TestVisibility;
	FVector LocalKm = FVector::ZeroVector;
	ESolarDestination CurrentDestination = ESolarDestination::Earth;
	double CurrentTime = 0.0;
	FVector ArrivalDirection = FVector::ForwardVector;
};
