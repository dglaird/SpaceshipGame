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
		JumpTarget = static_cast<ESolarDestination>((static_cast<uint8>(JumpTarget) + 1) % 3);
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

void ASpacePilotPawn::DrawSolarInstruments(AHUD& HUD, UCanvas& Canvas, bool bMap)
{
	if (!SolarScene || !GEngine) return;
	const float W = Canvas.SizeX, H = Canvas.SizeY;
	const FLinearColor White(0.85f, 0.94f, 1.0f);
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
		HUD.DrawText(TEXT("SLIP-SPACE"), White, W * 0.5f - 48, H * 0.42f, GEngine->GetMediumFont());
		return;
	}
	DrawSunFlare(Canvas);
	HUD.DrawRect(FLinearColor(0.015f, 0.025f, 0.05f, 0.78f), 12, 12, FMath::Min(W - 24, 545.0f), bMap ? 440 : 70);
	const auto Label = [&HUD, &White](const FString& Text, float X, float Y) { HUD.DrawText(Text, White, X, Y, GEngine->GetSmallFont()); };
	const FVector Km = SolarScene->PositionKm();
	const TCHAR* Here = ASolarFlightScene::DestinationName(SolarScene->Destination());
	const TCHAR* There = ASolarFlightScene::DestinationName(JumpTarget);
	Label(FString::Printf(TEXT("%s   Altitude %.0f km   Range %d   Throttle %.0f%%"), Here, SolarScene->AltitudeKm(), SpeedRange, Throttle * 100), 24, 19);
	Label(FString::Printf(TEXT("%.3f km/s   Accel %+.3f km/s²%s"), CurrentSpeed / 100000.0, SolarAcceleration,
		bBoundary ? TEXT("   Turn toward the flight area") : TEXT("")), 24, 39);
	Label(bJumpArmed ? FString::Printf(TEXT("Jump to %s armed   Enter: confirm"), There) :
		FString::Printf(TEXT("[ / ]: range   M: map   N: target   J: arm %s"), There), 24, 59);
	if (!bMap)
	{
		const auto* PC = Cast<APlayerController>(GetController());
		if (PC)
		{
			const auto LabelBody = [&](const FString& Name, const FVector& Position)
			{
				FVector2D Screen;
				if (PC->ProjectWorldLocationToScreen(Position, Screen) &&
					Screen.X > 50 && Screen.X < W - 75 && Screen.Y > 105 && Screen.Y < H - 30)
				{
					HUD.DrawRect(FLinearColor(0.01f, 0.025f, 0.046f, 0.8f), Screen.X + 9, Screen.Y + 7, 56, 18);
					Label(Name, Screen.X + 13, Screen.Y + 8);
				}
			};
			LabelBody(TEXT("Sun"), SolarScene->SunLabelPosition());
			if (SolarScene->Destination() != ESolarDestination::Saturn)
			{
				LabelBody(TEXT("Earth"), SolarScene->BodyLabelPosition(ESolarDestination::Earth));
				LabelBody(TEXT("Moon"), SolarScene->BodyLabelPosition(ESolarDestination::Moon));
			}
			else LabelBody(TEXT("Saturn"), SolarScene->BodyLabelPosition(ESolarDestination::Saturn));
		}
		return;
	}
	Label(FString::Printf(TEXT("Sun-centered J2000    X %.0f   Y %.0f   Z %.0f km"), Km.X, Km.Y, Km.Z), 24, 91);
	Label(FString::Printf(TEXT("Sun %.0f km    Jump to %s %.0f km"), SolarScene->SunDistanceKm(), There, SolarScene->JumpDistanceKm(JumpTarget, SolarSeconds)), 24, 111);
	Label(TEXT("Ecliptic plane · planet markers enlarged"), 24, 133);
	const FVector2D Origin(60, 407);
	const double Plot = FMath::Min(W - 130, 330.0f) / 1.2e9;
	HUD.DrawLine(25, Origin.Y, Origin.X + 1.2e9 * Plot, Origin.Y, Blue, 1.0f);
	HUD.DrawLine(Origin.X, Origin.Y + 14, Origin.X, Origin.Y - 1.2e9 * Plot, Blue, 1.0f);
	Label(TEXT("+X"), Origin.X + 1.2e9 * Plot, Origin.Y);
	Label(TEXT("+Y"), Origin.X + 5, Origin.Y - 1.2e9 * Plot);
	const auto PlotBody = [&](const FString& Name, const FVector& P, const FLinearColor& Color)
	{
		const float X = Origin.X + P.X * Plot, Y = Origin.Y - P.Y * Plot;
		HUD.DrawRect(Color, X - 2, Y - 2, 5, 5);
		Label(Name, X + 6, Y - 7);
	};
	PlotBody(TEXT("Sun"), FVector::ZeroVector, FLinearColor::Yellow);
	PlotBody(TEXT("Earth / Moon"), ASolarFlightScene::EarthKm, Blue);
	PlotBody(TEXT("Saturn"), ASolarFlightScene::SaturnKm, FLinearColor(0.9, 0.72, 0.5));
	Label(TEXT("Moon shown with Earth at this zoom"), 24, 428);
}

FString ASpacePilotPawn::RadarText(double RangeKm) const
{
	constexpr int32 Width = 57, Height = 21;
	TCHAR Plot[Height][Width + 1] = {};
	for (int32 Y = 0; Y < Height; ++Y)
	{
		for (int32 X = 0; X < Width; ++X)
		{
			const double Radius = FVector2D((X - Width / 2) / 25.0, (Y - Height / 2) / 10.0).Length();
			Plot[Y][X] = FMath::Abs(Radius - 1.0) < 0.045 || FMath::Abs(Radius - 0.5) < 0.04
				? TEXT('·') : TEXT(' ');
		}
	}
	const FVector Position = SolarScene ? SolarScene->PositionKm() : GetActorLocation() / 100000.0;
	FString Legend;
	if (SolarScene)
	{
		const TCHAR* Names[] = { TEXT("Sun"), TEXT("Earth"), TEXT("Saturn"), TEXT("Moon") };
		const TCHAR Symbols[] = { TEXT('*'), TEXT('E'), TEXT('S'), TEXT('M') };
		for (int32 Index = 0; Index < 4; ++Index)
		{
			const FVector Center = Index == 0 ? FVector::ZeroVector : SolarScene->BodyPositionKm(static_cast<ESolarDestination>(Index - 1));
			const FVector Offset = Center - Position;
			if (Offset.Length() > RangeKm) continue;
			const int32 X = Width / 2 + FMath::RoundToInt(25 * Offset.X / RangeKm);
			const int32 Y = Height / 2 - FMath::RoundToInt(10 * Offset.Y / RangeKm);
			Plot[Y][X] = Symbols[Index];
			Legend += FString::Printf(TEXT("%c %s   "), Symbols[Index], Names[Index]);
		}
	}
	Plot[Height / 2][Width / 2] = TEXT('+');
	FString Result = FString::Printf(TEXT(" NAVIGATION RADAR                     %.0f km\n"), RangeKm);
	for (const auto& Row : Plot) Result += FString(Row) + TEXT("\n");
	Result += FString::Printf(TEXT(" + Ship    %s\n X %.0f    Y %.0f    Z %.0f km\n"), *Legend, Position.X, Position.Y, Position.Z);
	if (SolarScene)
	{
		Result += FString::Printf(TEXT(" %s  >  %s   %.0f km   %s"),
			ASolarFlightScene::DestinationName(SolarScene->Destination()), ASolarFlightScene::DestinationName(JumpTarget),
			SolarScene->JumpDistanceKm(JumpTarget, SolarSeconds), IsInSlipSpace() ? TEXT("JUMPING") :
			bJumpArmed ? TEXT("ARMED") : TEXT("READY"));
	}
	return Result;
}
