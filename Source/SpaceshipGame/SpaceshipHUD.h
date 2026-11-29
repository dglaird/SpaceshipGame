#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "SpaceshipHUD.generated.h"

class FJsonObject;
class SVerticalBox;
class SWidget;
class SWindow;
class UTexture2D;

UCLASS()
class SPACESHIPGAME_API ASpaceshipHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void DrawHUD() override;
	virtual void Tick(float DeltaSeconds) override;

	bool IsFlying() const { return ActiveRun.IsValid(); }
	bool IsCoPilotLampOn() const { return bLampOn; }
	void PressCoPilotButton();

private:
	void ConfigureCockpitWindows();
	void ShowMenu();
	void ShowSelection();
	void ShowOptions();
	void ShowParent();
	void ShowProfileEditor(TSharedPtr<FJsonObject> Profile);
	void ShowProfileHistory(TSharedPtr<FJsonObject> Profile);
	void StartFlight();
	void FinishFlight();
	void ExportHistory();
	void Heading(const FString& Title, const FString& Detail = {});
	void Button(const FString& Label, TFunction<void()> Action, bool bEnabled = true, bool bPrimary = false);
	void CrewStatus(int32 CurrentSeat);
	bool Save();
	bool Load();
	int32 Age(const FJsonObject& Profile) const;

	TSharedPtr<FJsonObject> Database;
	TSharedPtr<FJsonObject> ActiveRun;
	TArray<TSharedPtr<FJsonObject>> Crew;
	TArray<int32> Difficulty;
	TSharedPtr<SVerticalBox> Menu;
	TSharedPtr<SWidget> Overlay;
	TSharedPtr<SWindow> ConsoleWindow;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTexture2D>> Portraits;
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> ConsoleStars;
	FString Storage;
	FString Status;
	bool bParentUnlocked = false;
	bool bPendingCockpit = false;
	bool bSolarMission = false, bShowSolarMap = false;
	bool bLampOn = false;
	bool bStorageReady = false;
	double NextPinAttempt = 0.0;
	double FlightStarted = 0.0;
	double NextPrompt = 0.0;
	double PromptDeadline = 0.0;
	int32 Prompts = 0, Answers = 0;
	float Door = 0.0f;
};
