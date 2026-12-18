#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "InputActionValue.h"
#include "SpacePilotPawn.generated.h"

class ASolarFlightScene;
enum class ESolarDestination : uint8;
class FJsonObject;
class UCameraComponent;
class UTexture2D;
class UStaticMeshComponent;
class UInputAction;
class UInputMappingContext;

UCLASS()
class SPACESHIPGAME_API ASpacePilotPawn : public APawn
{
	GENERATED_BODY()

public:
	ASpacePilotPawn();
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void PawnClientRestart() override;

	void ApplyCockpitThrottle(float Value);
	float GetThrottle() const { return Throttle; }
	float GetSpeed() const { return CurrentSpeed; }
	int32 GetFlightRange() const { return SpeedRange; }
	void PrepareCrewFlight(float Rate, float Assist, bool bSolar);
	void StopSolarFlight();
	bool HasSolarFlight() const { return SolarScene != nullptr; }
	bool IsInSlipSpace() const { return SlipSeconds > 0.0; }
	void SelectJump();
	void CycleJumpTarget();
	void ConfirmJump();
	void AdjustSpeedRange(int32 Step);
	void RadarContacts(FVector& Position, TArray<TPair<FString, FVector>>& Contacts) const;
	void WriteSolarTelemetry(FJsonObject& State) const;
	void DrawSolarInstruments(class AHUD& HUD, class UCanvas& Canvas);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	friend class FSolarFlightAutomationTest;
	void UpdateCockpitPanels(float DeltaSeconds);
	void SetSolarDestination(ESolarDestination Destination);
	bool TickSolarControls(float DeltaSeconds);
	void DrawSunFlare(UCanvas& Canvas);

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> SunFlareTexture;

	UPROPERTY(Transient)
	TObjectPtr<ASolarFlightScene> SolarScene;
	double SolarSeconds = 0.0, SlipSeconds = 0.0, SolarAcceleration = 0.0;
	int32 SpeedRange = 1;
	ESolarDestination JumpTarget{};
	double LastSolarFrame = 0.0, NextHitchLog = 0.0;
	bool bJumpArmed = false, bBoundary = false;

	void CreateInputObjects();

#if PLATFORM_MAC || PLATFORM_WINDOWS
	struct FPanelIO;
	TSharedPtr<FPanelIO, ESPMode::ThreadSafe> PanelIO;
	double NextPanelUpdate = 0.0;
	FString PanelPage = TEXT("overview");
#endif
	FTransform LaunchTransform;
	float CrewTurnRate = 1.0f;
	void HandleFlightYaw(const FInputActionValue& Value);
	void HandleFlightPitch(const FInputActionValue& Value);
	void HandleMouseYaw(const FInputActionValue& Value);
	void HandleMousePitch(const FInputActionValue& Value);
	void HandleRoll(const FInputActionValue& Value);
	void HandleThrottle(const FInputActionValue& Value);
	void HandleThrottleSet(const FInputActionValue& Value);
	void ResetFlight(const FInputActionValue& Value);
	static float ShapeFlightAxis(float Value);

	UPROPERTY(VisibleAnywhere, Category="Ship")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, Category="Ship")
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(VisibleAnywhere, Category="Ship")
	TObjectPtr<UStaticMeshComponent> Hull;

	UPROPERTY(VisibleAnywhere, Category="Ship")
	TObjectPtr<UStaticMeshComponent> LeftWing;

	UPROPERTY(VisibleAnywhere, Category="Ship")
	TObjectPtr<UStaticMeshComponent> RightWing;

	UPROPERTY(VisibleAnywhere, Category="Ship")
	TObjectPtr<UStaticMeshComponent> EngineLeft;

	UPROPERTY(VisibleAnywhere, Category="Ship")
	TObjectPtr<UStaticMeshComponent> EngineRight;

	UPROPERTY(EditAnywhere, Category="Flight", meta=(ClampMin="0.0"))
	float MaxSpeed = 900.0f;

	UPROPERTY(EditAnywhere, Category="Flight", meta=(ClampMin="0.0"))
	float PitchRate = 24.0f;

	UPROPERTY(EditAnywhere, Category="Flight", meta=(ClampMin="0.0"))
	float YawRate = 26.0f;

	UPROPERTY(EditAnywhere, Category="Flight", meta=(ClampMin="0.0"))
	float RollRate = 28.0f;

	UPROPERTY(EditAnywhere, Category="Flight Assist")
	bool bStabilityAssistEnabled = true;

	UPROPERTY(EditAnywhere, Category="Flight Assist", meta=(ClampMin="0.1"))
	float StabilityAssistSpeed = 1.8f;

	UPROPERTY(EditAnywhere, Category="Flight Assist", meta=(ClampMin="0.0", ClampMax="89.0"))
	float MaxPitchAngle = 55.0f;

	UPROPERTY(EditAnywhere, Category="Flight Assist", meta=(ClampMin="0.0", ClampMax="89.0"))
	float MaxBankAngle = 65.0f;

	UPROPERTY(EditAnywhere, Category="Flight", meta=(ClampMin="0.0"))
	float MouseDegreesPerPixel = 0.045f;

	float YawInput = 0.0f;
	float PitchInput = 0.0f;
	double LastPanelThrottle = -100.0;
	float PanelThrottle = 0;
	float Throttle = 0.10f;
	float ThrottleInput = 0.0f;
	float CurrentSpeed = 90.0f;
	float RollInput = 0.0f;
	float SmoothedYawInput = 0.0f;
	float SmoothedPitchInput = 0.0f;
	float SmoothedRollInput = 0.0f;
	float MouseAssistPause = 0.0f;

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> FlightMappingContext;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> FlightYawAction;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> FlightPitchAction;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> MouseYawAction;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> MousePitchAction;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> RollAction;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ThrottleAction;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ThrottleSetAction;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ResetAction;
};
