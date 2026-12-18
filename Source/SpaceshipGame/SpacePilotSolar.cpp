#include "SpacePilotPawn.h"

#include "Camera/CameraComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "SolarFlightScene.h"

void ASpacePilotPawn::StopSolarFlight()
{
	if (SolarScene)
	{
		SolarScene->Destroy();
		SolarScene = nullptr;
	}
	SlipSeconds = 0.0;
}

void ASpacePilotPawn::SetSolarDestination(ESolarDestination Destination)
{
	SolarScene->Enter(Destination, SolarSeconds);
	JumpTarget = Destination == ESolarDestination::Earth ? ESolarDestination::Saturn : ESolarDestination::Earth;
	ResetFlight(FInputActionValue());
	SolarAcceleration = 0.0;
	bJumpArmed = bBoundary = false;
	SolarScene->RenderFrom(Camera->GetComponentLocation(), SolarSeconds);
}

void ASpacePilotPawn::SelectJump()
{
	if (HasSolarFlight() && !IsInSlipSpace()) bJumpArmed = true;
}

void ASpacePilotPawn::CycleJumpTarget()
{
	if (!SolarScene || IsInSlipSpace()) return;
	do
	{
		JumpTarget = static_cast<ESolarDestination>((static_cast<uint8>(JumpTarget) + 1) % static_cast<uint8>(ESolarDestination::Count));
	}
	while (JumpTarget == SolarScene->Destination());
	bJumpArmed = false;
}

void ASpacePilotPawn::ConfirmJump()
{
	if (HasSolarFlight() && bJumpArmed && !IsInSlipSpace())
	{
		bJumpArmed = false;
		SlipSeconds = 2.4;
		CurrentSpeed = 0;
		SolarAcceleration = 0;
	}
}

void ASpacePilotPawn::AdjustSpeedRange(int32 Step)
{
	if (HasSolarFlight() && !IsInSlipSpace()) SpeedRange = FMath::Clamp(SpeedRange + Step, 1, 10);
}

bool ASpacePilotPawn::TickSolarControls(float DeltaSeconds)
{
	if (!SolarScene) return false;
	const double WallTime = FPlatformTime::Seconds();
	if (LastSolarFrame > 0 && WallTime - LastSolarFrame >= 0.25 && WallTime >= NextHitchLog)
	{
		UE_LOG(LogTemp, Warning, TEXT("Solar flight frame gap %.0f ms"), (WallTime - LastSolarFrame) * 1000.0);
		NextHitchLog = WallTime + 1.0;
	}
	LastSolarFrame = WallTime;
	SolarSeconds += DeltaSeconds;
	if (IsInSlipSpace())
	{
		const double Previous = SlipSeconds;
		SlipSeconds = FMath::Max(0.0, SlipSeconds - DeltaSeconds);
		if (Previous > 1.2 && SlipSeconds <= 1.2) SetSolarDestination(JumpTarget);
		return true;
	}
	if (const auto* PC = Cast<APlayerController>(GetController()))
	{
		if (PC->WasInputKeyJustPressed(EKeys::RightBracket) || PC->WasInputKeyJustPressed(EKeys::Gamepad_DPad_Up)) AdjustSpeedRange(1);
		if (PC->WasInputKeyJustPressed(EKeys::LeftBracket) || PC->WasInputKeyJustPressed(EKeys::Gamepad_DPad_Down)) AdjustSpeedRange(-1);
		if (PC->WasInputKeyJustPressed(EKeys::N)) CycleJumpTarget();
		if (PC->WasInputKeyJustPressed(EKeys::J)) SelectJump();
		if (PC->WasInputKeyJustPressed(EKeys::Enter)) ConfirmJump();
	}
	return IsInSlipSpace();
}

void ASpacePilotPawn::WriteSolarTelemetry(FJsonObject& State) const
{
	if (!SolarScene) return;
	const FVector Km = SolarScene->PositionKm();
	State.SetNumberField(TEXT("speed_km_s"), CurrentSpeed / 100000.0);
	State.SetNumberField(TEXT("accel_km_s2"), SolarAcceleration);
	State.SetNumberField(TEXT("speed_range"), SpeedRange);
	State.SetStringField(TEXT("location"), ASolarFlightScene::DestinationName(SolarScene->Destination()));
	State.SetStringField(TEXT("jump_target"), ASolarFlightScene::DestinationName(JumpTarget));
	State.SetStringField(TEXT("jump_state"), IsInSlipSpace() ? TEXT("jumping") : bJumpArmed ? TEXT("armed") : TEXT("ready"));
	State.SetNumberField(TEXT("altitude_km"), SolarScene->AltitudeKm());
	State.SetNumberField(TEXT("sun_distance_km"), SolarScene->SunDistanceKm());
	State.SetNumberField(TEXT("jump_distance_km"), SolarScene->JumpDistanceKm(JumpTarget, SolarSeconds));
	State.SetNumberField(TEXT("x_km"), Km.X);
	State.SetNumberField(TEXT("y_km"), Km.Y);
	State.SetNumberField(TEXT("z_km"), Km.Z);
	State.SetBoolField(TEXT("flight_boundary"), bBoundary);
}

void ASpacePilotPawn::DrawSunFlare(UCanvas& Canvas)
{
	const auto* PC = Cast<APlayerController>(GetController());
	FVector2D Screen;
	if (!PC || !PC->ProjectWorldLocationToScreen(SolarScene->SunLabelPosition(), Screen)) return;

	const FVector2D Center(Canvas.SizeX * 0.5, Canvas.SizeY * 0.5);
	const FVector2D Axis = Center - Screen;
	const double ScreenRadius = FMath::Max(FMath::Abs(Axis.X) / Center.X, FMath::Abs(Axis.Y) / Center.Y);
	const double Strength = SolarScene->SunFlareScale() * SolarScene->SunVisibility() *
		(1.0 - FMath::SmoothStep(0.65, 1.08, ScreenRadius));
	if (Strength < 0.002) return;

	if (!SunFlareTexture)
	{
		constexpr int32 Size = 128;
		TArray<FColor> Pixels;
		Pixels.SetNumUninitialized(Size * Size);
		for (int32 Y = 0; Y < Size; ++Y)
		{
			for (int32 X = 0; X < Size; ++X)
			{
				const FVector2D UV((X + 0.5) * 2.0 / Size - 1.0, (Y + 0.5) * 2.0 / Size - 1.0);
				const double Distance = UV.Length();
				const double Glow = FMath::Exp(-5.0 * Distance) * (1.0 - FMath::SmoothStep(0.5, 1.0, Distance));
				const uint8 Value = FMath::RoundToInt(255.0 * Glow);
				Pixels[Y * Size + X] = FColor(Value, Value, Value, 255);
			}
		}
		SunFlareTexture = UTexture2D::CreateTransient(Size, Size, PF_B8G8R8A8, NAME_None,
			TConstArrayView64<uint8>(reinterpret_cast<const uint8*>(Pixels.GetData()), Pixels.Num() * sizeof(FColor)));
		if (!SunFlareTexture) return;
		SunFlareTexture->SRGB = false;
		SunFlareTexture->NeverStream = true;
		SunFlareTexture->UpdateResource();
	}

	const double Scale = SolarScene->SunFlareScale();
	const double FrameSize = FMath::Min(Canvas.SizeX, Canvas.SizeY);
	const auto Glow = [&](const FVector2D& Position, const FVector2D& Size, const FLinearColor& Color)
	{
		Canvas.K2_DrawTexture(SunFlareTexture, Position - Size * 0.5, Size, FVector2D::ZeroVector,
			FVector2D::UnitVector, Color.CopyWithNewOpacity(1.0f), BLEND_Additive);
	};
	const double Halo = FrameSize * (0.11 + Scale * 0.30);
	Glow(Screen, FVector2D(Halo), FLinearColor(1.0, 0.51, 0.20) * (0.60 * Strength));
	Glow(Screen, FVector2D(Halo * 0.29), FLinearColor(1.0, 0.86, 0.62) * (0.85 * Strength));
	Glow(Screen, FVector2D(Halo * 0.84, Halo * 0.062), FLinearColor(1.0, 0.63, 0.33) * (0.38 * Strength));
	if (Axis.SizeSquared() > FMath::Square(FrameSize * 0.09))
	{
		Glow(Screen + Axis * 1.22, FVector2D(Halo * 0.28), FLinearColor(0.38, 0.66, 1.0) * (0.33 * Strength));
		Glow(Screen + Axis * 1.56, FVector2D(Halo * 0.48), FLinearColor(1.0, 0.44, 0.29) * (0.21 * Strength));
	}
}

void ASpacePilotPawn::DrawSolarInstruments(AHUD& HUD, UCanvas& Canvas)
{
	if (!SolarScene || !GEngine) return;
	const float W = Canvas.SizeX, H = Canvas.SizeY;
	const FLinearColor Blue(0.25f, 0.72f, 1.0f);
	if (IsInSlipSpace())
	{
		HUD.DrawRect(FLinearColor(0.007f, 0.018f, 0.06f), 0, 0, W, H);
		for (int32 I = 0; I < 38; ++I)
		{
			const double A = I * 2.39996323;
			const double D = FMath::Frac((2.4 - SlipSeconds) * 0.85 + I * 0.371);
			const double DX = FMath::Cos(A) * W * 0.75, DY = FMath::Sin(A) * H * 0.75;
			HUD.DrawLine(W / 2 + DX * D, H / 2 + DY * D, W / 2 + DX * (D + 0.08), H / 2 + DY * (D + 0.08), Blue, 2.0f);
		}
		return;
	}
	DrawSunFlare(Canvas);
}

void ASpacePilotPawn::RadarContacts(FVector& Position, TArray<TPair<FString, FVector>>& Contacts) const
{
	Position = SolarScene ? SolarScene->PositionKm() : GetActorLocation() / 100000.0;
	if (!SolarScene) return;
	Contacts.Emplace(TEXT("Sun"), -Position);
	for (uint8 Index = 0; Index < static_cast<uint8>(ESolarDestination::Count); ++Index)
	{
		const auto Target = static_cast<ESolarDestination>(Index);
		Contacts.Emplace(ASolarFlightScene::DestinationName(Target), SolarScene->BodyPositionKm(Target) - Position);
	}
}
