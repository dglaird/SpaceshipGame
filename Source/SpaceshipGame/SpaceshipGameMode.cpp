#include "SpaceshipGameMode.h"

#include "SpacePilotPawn.h"
#include "SpaceSceneActor.h"
#include "SpaceshipHUD.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

ASpaceshipGameMode::ASpaceshipGameMode()
{
	DefaultPawnClass = ASpacePilotPawn::StaticClass();
	HUDClass = ASpaceshipHUD::StaticClass();
}

void ASpaceshipGameMode::StartPlay()
{
	Super::StartPlay();
	if (UWorld* World = GetWorld())
	{
		// Keep the current built-in Entry map playable until the saved starting level exists.
		// If the level already contains the scene actor, do not create a duplicate.
		if (!UGameplayStatics::GetActorOfClass(World, ASpaceSceneActor::StaticClass()))
		{
			World->SpawnActor<ASpaceSceneActor>(ASpaceSceneActor::StaticClass(), FTransform::Identity);
		}
	}
}
