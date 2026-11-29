#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SpaceSceneActor.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class USceneComponent;
class UDirectionalLightComponent;
class USkyLightComponent;
class USkyAtmosphereComponent;

UCLASS()
class SPACESHIPGAME_API ASpaceSceneActor : public AActor
{
	GENERATED_BODY()

public:
	ASpaceSceneActor();
	virtual void OnConstruction(const FTransform& Transform) override;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UDirectionalLightComponent> KeyLight;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USkyLightComponent> FillLight;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USkyAtmosphereComponent> SkyAtmosphere;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UInstancedStaticMeshComponent> StarField;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> BluePlanet;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> GoldPlanet;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> NavigationBeacon;
};
