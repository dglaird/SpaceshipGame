#include "SpacePilotPawn.h"
#include "SpaceshipHUD.h"
#include "SolarFlightScene.h"

#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/LocalPlayer.h"

namespace
{
	UInputAction* MakeAction(UObject* Outer, const TCHAR* Name, EInputActionValueType ValueType)
	{
		UInputAction* Action = NewObject<UInputAction>(Outer, Name);
		Action->ValueType = ValueType;
		return Action;
	}

	void AddScaledKey(UInputMappingContext* Context, UInputAction* Action, const FKey& Key, const FVector& Scale)
	{
		FEnhancedActionKeyMapping& Mapping = Context->MapKey(Action, Key);
		if (!Scale.Equals(FVector::OneVector))
		{
			UInputModifierScalar* Modifier = NewObject<UInputModifierScalar>(Context);
			Modifier->Scalar = Scale;
			Mapping.Modifiers.Add(Modifier);
		}
	}
}

ASpacePilotPawn::ASpacePilotPawn()
{
	PrimaryActorTick.bCanEverTick = true;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("FlightCamera"));
	Camera->SetupAttachment(SceneRoot);
	Camera->SetRelativeLocation(FVector(120.0f, 0.0f, 85.0f));
	Camera->FieldOfView = 100.0f;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (CubeMesh.Succeeded())
	{
		Hull = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Hull"));
		Hull->SetupAttachment(SceneRoot);
		Hull->SetStaticMesh(CubeMesh.Object);
		Hull->SetRelativeLocation(FVector(80.0f, 0.0f, 0.0f));
		Hull->SetRelativeScale3D(FVector(2.45f, 0.58f, 0.42f));
		Hull->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Hull->SetOwnerNoSee(true);

		LeftWing = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeftWing"));
		LeftWing->SetupAttachment(SceneRoot);
		LeftWing->SetStaticMesh(CubeMesh.Object);
		LeftWing->SetRelativeLocation(FVector(5.0f, -100.0f, -5.0f));
		LeftWing->SetRelativeRotation(FRotator(0.0f, -12.0f, 0.0f));
		LeftWing->SetRelativeScale3D(FVector(0.95f, 1.45f, 0.13f));
		LeftWing->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		LeftWing->SetOwnerNoSee(true);

		RightWing = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RightWing"));
		RightWing->SetupAttachment(SceneRoot);
		RightWing->SetStaticMesh(CubeMesh.Object);
		RightWing->SetRelativeLocation(FVector(5.0f, 100.0f, -5.0f));
		RightWing->SetRelativeRotation(FRotator(0.0f, 12.0f, 0.0f));
		RightWing->SetRelativeScale3D(FVector(0.95f, 1.45f, 0.13f));
		RightWing->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		RightWing->SetOwnerNoSee(true);
	}
	if (SphereMesh.Succeeded())
	{
		EngineLeft = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("EngineLeft"));
		EngineLeft->SetupAttachment(SceneRoot);
		EngineLeft->SetStaticMesh(SphereMesh.Object);
		EngineLeft->SetRelativeLocation(FVector(-45.0f, -48.0f, 0.0f));
		EngineLeft->SetRelativeScale3D(FVector(0.24f, 0.24f, 0.24f));
		EngineLeft->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		EngineLeft->SetOwnerNoSee(true);

		EngineRight = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("EngineRight"));
		EngineRight->SetupAttachment(SceneRoot);
		EngineRight->SetStaticMesh(SphereMesh.Object);
		EngineRight->SetRelativeLocation(FVector(-45.0f, 48.0f, 0.0f));
		EngineRight->SetRelativeScale3D(FVector(0.24f, 0.24f, 0.24f));
		EngineRight->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		EngineRight->SetOwnerNoSee(true);
	}

	CreateInputObjects();
}

void ASpacePilotPawn::CreateInputObjects()
{
	if (FlightMappingContext) return;

	FlightMappingContext = NewObject<UInputMappingContext>(this, TEXT("IMC_Flight_Runtime"));
	FlightYawAction = MakeAction(this, TEXT("IA_FlightYaw_Runtime"), EInputActionValueType::Axis1D);
	FlightPitchAction = MakeAction(this, TEXT("IA_FlightPitch_Runtime"), EInputActionValueType::Axis1D);
	MouseYawAction = MakeAction(this, TEXT("IA_MouseYaw_Runtime"), EInputActionValueType::Axis1D);
	MousePitchAction = MakeAction(this, TEXT("IA_MousePitch_Runtime"), EInputActionValueType::Axis1D);
	RollAction = MakeAction(this, TEXT("IA_Roll_Runtime"), EInputActionValueType::Axis1D);
	ThrottleAction = MakeAction(this, TEXT("IA_Throttle_Runtime"), EInputActionValueType::Axis1D);
	ThrottleSetAction = MakeAction(this, TEXT("IA_ThrottleSet_Runtime"), EInputActionValueType::Axis1D);
	ResetAction = MakeAction(this, TEXT("IA_ResetFlight_Runtime"), EInputActionValueType::Boolean);

	AddScaledKey(FlightMappingContext, FlightYawAction, EKeys::Gamepad_LeftX, FVector::OneVector);
	AddScaledKey(FlightMappingContext, FlightYawAction, EKeys::Left, FVector(-1.0f, 1.0f, 1.0f));
	AddScaledKey(FlightMappingContext, FlightYawAction, EKeys::Right, FVector::OneVector);
	// The Extreme 3D Pro reports forward/back opposite to the desired flight pitch.
	// Pulling the stick back should raise the nose, so invert this gamepad axis.
	AddScaledKey(FlightMappingContext, FlightPitchAction, EKeys::Gamepad_LeftY, FVector(-1.0f, 1.0f, 1.0f));
	AddScaledKey(FlightMappingContext, FlightPitchAction, EKeys::Up, FVector::OneVector);
	AddScaledKey(FlightMappingContext, FlightPitchAction, EKeys::Down, FVector(-1.0f, 1.0f, 1.0f));
	AddScaledKey(FlightMappingContext, FlightPitchAction, EKeys::W, FVector::OneVector);
	AddScaledKey(FlightMappingContext, FlightPitchAction, EKeys::S, FVector(-1.0f, 1.0f, 1.0f));
	AddScaledKey(FlightMappingContext, MouseYawAction, EKeys::MouseX, FVector(MouseDegreesPerPixel, 1.0f, 1.0f));
	AddScaledKey(FlightMappingContext, MousePitchAction, EKeys::MouseY, FVector(-MouseDegreesPerPixel, 1.0f, 1.0f));
	AddScaledKey(FlightMappingContext, RollAction, EKeys::A, FVector(-1.0f, 1.0f, 1.0f));
	AddScaledKey(FlightMappingContext, RollAction, EKeys::D, FVector::OneVector);
	// The HID plugin publishes the twist control as the right-stick X axis.
	AddScaledKey(FlightMappingContext, RollAction, EKeys::Gamepad_RightX, FVector(-1.0f, 1.0f, 1.0f));
	AddScaledKey(FlightMappingContext, ThrottleAction, EKeys::E, FVector::OneVector);
	AddScaledKey(FlightMappingContext, ThrottleAction, EKeys::Q, FVector(-1.0f, 1.0f, 1.0f));
	AddScaledKey(FlightMappingContext, ThrottleSetAction, EKeys::Gamepad_RightTriggerAxis, FVector::OneVector);
	FlightMappingContext->MapKey(ResetAction, EKeys::R);
	FlightMappingContext->MapKey(ResetAction, EKeys::Gamepad_FaceButton_Bottom);
}

void ASpacePilotPawn::BeginPlay()
{
	Super::BeginPlay();
	LaunchTransform = GetActorTransform();
	CreateInputObjects();
}

void ASpacePilotPawn::PawnClientRestart()
{
	Super::PawnClientRestart();
	CreateInputObjects();
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (ULocalPlayer* LocalPlayer = PC->GetLocalPlayer())
		{
			if (UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
			{
				Subsystem->ClearAllMappings();
				Subsystem->AddMappingContext(FlightMappingContext, 0);
			}
		}
		const auto* HUD = PC->GetHUD<ASpaceshipHUD>();
		PC->bShowMouseCursor = HUD && !HUD->IsFlying();
		if (PC->bShowMouseCursor) PC->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false));
		else PC->SetInputMode(FInputModeGameOnly());
	}
}

void ASpacePilotPawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	CreateInputObjects();
	if (UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		EnhancedInput->BindAction(FlightYawAction, ETriggerEvent::Triggered, this, &ASpacePilotPawn::HandleFlightYaw);
		EnhancedInput->BindAction(FlightYawAction, ETriggerEvent::Completed, this, &ASpacePilotPawn::HandleFlightYaw);
		EnhancedInput->BindAction(FlightPitchAction, ETriggerEvent::Triggered, this, &ASpacePilotPawn::HandleFlightPitch);
		EnhancedInput->BindAction(FlightPitchAction, ETriggerEvent::Completed, this, &ASpacePilotPawn::HandleFlightPitch);
		// In first-person mode, relative mouse movement from the Mac trackpad steers directly.
		EnhancedInput->BindAction(MouseYawAction, ETriggerEvent::Triggered, this, &ASpacePilotPawn::HandleMouseYaw);
		EnhancedInput->BindAction(MousePitchAction, ETriggerEvent::Triggered, this, &ASpacePilotPawn::HandleMousePitch);
		EnhancedInput->BindAction(RollAction, ETriggerEvent::Triggered, this, &ASpacePilotPawn::HandleRoll);
		EnhancedInput->BindAction(RollAction, ETriggerEvent::Completed, this, &ASpacePilotPawn::HandleRoll);
		EnhancedInput->BindAction(ThrottleAction, ETriggerEvent::Triggered, this, &ASpacePilotPawn::HandleThrottle);
		EnhancedInput->BindAction(ThrottleAction, ETriggerEvent::Completed, this, &ASpacePilotPawn::HandleThrottle);
		EnhancedInput->BindAction(ThrottleSetAction, ETriggerEvent::Triggered, this, &ASpacePilotPawn::HandleThrottleSet);
		EnhancedInput->BindAction(ThrottleSetAction, ETriggerEvent::Completed, this, &ASpacePilotPawn::HandleThrottleSet);
		EnhancedInput->BindAction(ResetAction, ETriggerEvent::Started, this, &ASpacePilotPawn::ResetFlight);
	}
}

void ASpacePilotPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (const auto* PC = Cast<APlayerController>(GetController()))
	{
		if (const auto* HUD = PC->GetHUD<ASpaceshipHUD>(); HUD && !HUD->IsFlying())
		{
			UpdateCockpitPanels(DeltaSeconds);
			return;
		}
	}
	if (TickSolarControls(DeltaSeconds))
	{
		UpdateCockpitPanels(DeltaSeconds);
		return;
	}
	Throttle = FMath::Clamp(Throttle + ThrottleInput * DeltaSeconds * 0.55f, 0.0f, 1.0f);
	const float PreviousSpeed = CurrentSpeed;
	const float Maximum = HasSolarFlight() ? 2.0f * FMath::Pow(250.0f, (SpeedRange - 1) / 9.0f) * 100000.0f : MaxSpeed;
	CurrentSpeed = FMath::FInterpTo(CurrentSpeed, Throttle * Maximum, DeltaSeconds, 0.35f);

	const float TargetYaw = ShapeFlightAxis(YawInput);
	const float TargetPitch = ShapeFlightAxis(PitchInput);
	const float TargetRoll = ShapeFlightAxis(RollInput);
	SmoothedYawInput = FMath::FInterpTo(SmoothedYawInput, TargetYaw, DeltaSeconds, 7.0f);
	SmoothedPitchInput = FMath::FInterpTo(SmoothedPitchInput, TargetPitch, DeltaSeconds, 7.0f);
	SmoothedRollInput = FMath::FInterpTo(SmoothedRollInput, TargetRoll, DeltaSeconds, 7.0f);

	AddActorLocalRotation(FRotator(
		SmoothedPitchInput * PitchRate * CrewTurnRate * DeltaSeconds,
		SmoothedYawInput * YawRate * CrewTurnRate * DeltaSeconds,
		SmoothedRollInput * RollRate * CrewTurnRate * DeltaSeconds));

	FRotator Attitude = GetActorRotation();
	Attitude.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Attitude.Pitch), -MaxPitchAngle, MaxPitchAngle);
	Attitude.Roll = FMath::Clamp(FRotator::NormalizeAxis(Attitude.Roll), -MaxBankAngle, MaxBankAngle);
	MouseAssistPause = FMath::Max(0.0f, MouseAssistPause - DeltaSeconds);
	if (bStabilityAssistEnabled && MouseAssistPause <= 0.0f)
	{
		if (TargetPitch == 0.0f)
		{
			Attitude.Pitch = FMath::FInterpTo(Attitude.Pitch, 0.0f, DeltaSeconds, StabilityAssistSpeed);
		}
		if (TargetRoll == 0.0f)
		{
			Attitude.Roll = FMath::FInterpTo(Attitude.Roll, 0.0f, DeltaSeconds, StabilityAssistSpeed);
		}
	}
	SetActorRotation(Attitude);
	if (SolarScene)
	{
		bBoundary = !SolarScene->Move(GetActorForwardVector() * (CurrentSpeed * DeltaSeconds / 100000.0), SolarSeconds);
		if (bBoundary) CurrentSpeed = 0.0f;
		SolarAcceleration = DeltaSeconds > 0 ? (CurrentSpeed - PreviousSpeed) / (100000.0 * DeltaSeconds) : 0.0;
		SolarScene->RenderFrom(Camera->GetComponentLocation(), SolarSeconds);
	}
	else AddActorLocalOffset(FVector(CurrentSpeed * DeltaSeconds, 0.0f, 0.0f), false);
	UpdateCockpitPanels(DeltaSeconds);
}

void ASpacePilotPawn::HandleFlightYaw(const FInputActionValue& Value)
{
	YawInput = Value.Get<float>();
}

void ASpacePilotPawn::HandleFlightPitch(const FInputActionValue& Value)
{
	PitchInput = Value.Get<float>();
}

void ASpacePilotPawn::HandleMouseYaw(const FInputActionValue& Value)
{
	AddActorLocalRotation(FRotator(0.0f, Value.Get<float>(), 0.0f));
	MouseAssistPause = 0.75f;
}

void ASpacePilotPawn::HandleMousePitch(const FInputActionValue& Value)
{
	AddActorLocalRotation(FRotator(Value.Get<float>(), 0.0f, 0.0f));
	MouseAssistPause = 0.75f;
}

void ASpacePilotPawn::HandleRoll(const FInputActionValue& Value)
{
	RollInput = Value.Get<float>();
}

void ASpacePilotPawn::HandleThrottle(const FInputActionValue& Value)
{
	ThrottleInput = Value.Get<float>();
}

void ASpacePilotPawn::HandleThrottleSet(const FInputActionValue& Value)
{
	if (const auto* PC = Cast<APlayerController>(GetController()))
		if (const auto* HUD = PC->GetHUD<ASpaceshipHUD>(); HUD && HUD->UsesMainTravelControls() &&
			FPlatformTime::Seconds() - LastPanelThrottle < 2.0) return;
	Throttle = FMath::Clamp(Value.Get<float>(), 0.0f, 1.0f);
	ThrottleInput = 0.0f;
}

void ASpacePilotPawn::PrepareCrewFlight(float Rate, float Assist, bool bSolar)
{
	ResetFlight(FInputActionValue());
	SetActorTransform(LaunchTransform);
	CrewTurnRate = Rate;
	StabilityAssistSpeed = Assist;
	StopSolarFlight();
	if (bSolar && (SolarScene = GetWorld()->SpawnActor<ASolarFlightScene>()))
	{
		SolarScene->HideTestScene();
		SpeedRange = 1;
		SolarSeconds = 0.0;
		LastSolarFrame = 0.0;
		SetSolarDestination(ESolarDestination::Earth);
	}
}

void ASpacePilotPawn::ResetFlight(const FInputActionValue& Value)
{
	SetActorRotation(SolarScene ? SolarScene->ArrivalFacing().Rotation() : FRotator::ZeroRotator);
	YawInput = 0.0f;
	PitchInput = 0.0f;
	SmoothedYawInput = 0.0f;
	SmoothedPitchInput = 0.0f;
	SmoothedRollInput = 0.0f;
	MouseAssistPause = 0.0f;
	Throttle = 0.10f;
	ThrottleInput = 0.0f;
	CurrentSpeed = SolarScene ? 0.0f : 90.0f;
	RollInput = 0.0f;
}

float ASpacePilotPawn::ShapeFlightAxis(float Value)
{
	constexpr float DeadZone = 0.14f;
	const float Magnitude = FMath::Abs(Value);
	if (Magnitude <= DeadZone)
	{
		return 0.0f;
	}

	const float Rescaled = (Magnitude - DeadZone) / (1.0f - DeadZone);
	return FMath::Sign(Value) * Rescaled * Rescaled;
}
