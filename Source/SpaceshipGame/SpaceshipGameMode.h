#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "SpaceshipGameMode.generated.h"

UCLASS()
class SPACESHIPGAME_API ASpaceshipGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ASpaceshipGameMode();
	virtual void StartPlay() override;
};
