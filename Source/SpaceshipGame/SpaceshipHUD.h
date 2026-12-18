#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "SpaceshipHUD.generated.h"

class FJsonObject;
class IInputProcessor;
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

	bool IsFlying() const { return ActiveRun.IsValid() && Door >= 1.0f; }
	bool IsCoPilotLampOn() const;
	bool IsDesktopCockpit() const { return bDesktopCockpit; }
	bool UsesMainTravelControls() const { return bMainTravel && IsFlying(); }
	void CockpitRocker(int32 Index);
	void CockpitLaunch();
	void WriteDashboard(FJsonObject& State) const;
	void SetCockpitLevel(const FString& Id, bool bOn, bool bChanged);
	void PressCockpitControl(const FString& Id);
	void DispatchCockpitAction(const FString& Action, const FString& Value = FString());
	void WriteLampOutputs(FJsonObject& State) const;
	void CycleRadarRange();
	bool HandleDesktopCockpitKey(FKey Key);
	void UpdateRadarSliders(int32 Coarse, int32 Fine);
	double RadarRangeKm() const;
	void PressCoPilotButton();

private:
	TSharedRef<SWidget> MakeRadarWidget();
	void ConfigureCockpitWindows();
	void ConfigureDesktopCockpit();
	void LoadCockpitControls();
	void SetVirtualAnalog(const FString& Id, float Value);
	void SetVirtualSwitch(const FString& Id, const FString& Action, int32 Index);
	bool VirtualLamp(const FString& Id) const;
	FText DesktopDisplayText(int32 Display) const;
	void ShowMenu();
	void ShowSelection();
	void AddProfileGrid(bool bManage);
	void ShowOptions();
	void ShowParent();
	void ShowProfileEditor(TSharedPtr<FJsonObject> Profile);
	void ShowProfileHistory(TSharedPtr<FJsonObject> Profile);
	void StartFlight();
	void BeginLaunch();
	void TickTravel(double Time);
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
	int32 ProfileSort = 0;
	TSharedPtr<SVerticalBox> Menu;
	TSharedPtr<SWidget> Overlay;
	TSharedPtr<SWindow> ConsoleWindow, RadarWindow;
	TSharedPtr<SWindow> DashboardWindow;
	TSharedPtr<FJsonObject> CockpitControls, LampFrame;
	TMap<FString, bool> VirtualSwitches, DefaultLamps;
	TMap<FString, float> VirtualAnalog;
	double NextVirtualFrame = 0.0;
	TSharedPtr<IInputProcessor> DesktopInput;
	bool bDesktopCockpit = false;
	TSharedPtr<FJsonObject> TravelCatalog, TravelIssue;
	FString TravelStatus;
	bool bMainTravel = false;
	bool bSelectingGame = false;
	enum class ELaunchPhase { Idle, Rockers, Boot, Ready, Opening };
	ELaunchPhase LaunchPhase = ELaunchPhase::Idle;
	uint8 LaunchStations = 0;
	double LaunchPhaseStarted = 0, TravelMessageUntil = 0;
	double TravelCooldownUntil = 0;
	int32 RadarPreset = 1;
	float RadarFine = 0.5f;
	int32 LastRadarCoarse = -1, LastRadarFine = -1;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTexture2D>> Portraits;
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> ConsoleStars;
	FString Storage;
	FString Status;
	bool bParentUnlocked = false;
	bool bPendingCockpit = false;
	bool bSolarMission = false;
	bool bLampOn = false;
	bool bStorageReady = false;
	double NextPinAttempt = 0.0;
	double FlightStarted = 0.0;
	double NextPrompt = 0.0;
	double PromptDeadline = 0.0;
	int32 Prompts = 0, Answers = 0;
	float Door = 0.0f;
};
