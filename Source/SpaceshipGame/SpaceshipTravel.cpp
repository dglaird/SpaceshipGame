#include "SpaceshipHUD.h"

#include "Dom/JsonObject.h"
#include "GameFramework/PlayerController.h"
#include "SpacePilotPawn.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	bool SupportsRelay(const FJsonObject& Issue)
	{
		const TSharedPtr<FJsonObject>* Crew = nullptr;
		const TSharedPtr<FJsonObject>* CoPilot = nullptr;
		const TSharedPtr<FJsonObject>* Activation = nullptr;
		const TSharedPtr<FJsonObject>* Updates = nullptr;
		const TSharedPtr<FJsonObject>* Resolution = nullptr;
		const TSharedPtr<FJsonObject>* Timeout = nullptr;
		const TSharedPtr<FJsonObject>* Success = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* Effects = nullptr;
		if (!Issue.HasTypedField<EJson::Array>(TEXT("game_modes")) ||
			!Issue.TryGetObjectField(TEXT("crew_requirements"), Crew) ||
			!(*Crew)->TryGetObjectField(TEXT("co_pilot"), CoPilot) ||
			!Issue.TryGetObjectField(TEXT("activation"), Activation) ||
			!Issue.TryGetObjectField(TEXT("initial_ship_updates"), Updates) ||
			!(*Updates)->TryGetArrayField(TEXT("effects"), Effects) || Effects->IsEmpty() ||
			!Issue.TryGetObjectField(TEXT("resolution"), Resolution) ||
			!(*Resolution)->TryGetObjectField(TEXT("timeout"), Timeout) ||
			!(*Resolution)->TryGetObjectField(TEXT("success"), Success)) return false;
		const auto Effect = (*Effects)[0]->AsObject();
		return Effect && Effect->HasTypedField<EJson::Number>(TEXT("period_seconds")) &&
			Effect->HasTypedField<EJson::Number>(TEXT("duty_cycle"));
	}
}

void ASpaceshipHUD::BeginLaunch()
{
	if (Crew.IsEmpty() || ActiveRun) return;
	TravelCatalog.Reset();
	TravelIssue.Reset();
	TravelStatus = TEXT("All Systems Normal");
	TravelMessageUntil = TravelCooldownUntil = 0;
	FString Json;
	if (FFileHelper::LoadFileToString(Json, *FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Cockpit/ShipStates.json"))))
	{
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), TravelCatalog);
	}
	const TSharedPtr<FJsonObject>* Modes = nullptr;
	const TSharedPtr<FJsonObject>* MainTravel = nullptr;
	if (!TravelCatalog || !TravelCatalog->TryGetObjectField(TEXT("game_modes"), Modes) ||
		!(*Modes)->TryGetObjectField(TEXT("main_travel"), MainTravel) ||
		!(*MainTravel)->HasTypedField<EJson::Object>(TEXT("scheduler")) ||
		!TravelCatalog->HasTypedField<EJson::Array>(TEXT("states")))
	{
		TravelCatalog.Reset();
		UE_LOG(LogTemp, Warning, TEXT("Main Travel could not load ShipStates.json."));
	}
	LaunchStations = 0;
	DefaultLamps.Reset();
	RadarPreset = 1;
	LastRadarCoarse = LastRadarFine = -1;
	bSelectingGame = false;
	LaunchPhase = ELaunchPhase::Rockers;
	LaunchPhaseStarted = FPlatformTime::Seconds();
	Heading(TEXT("Initiate Launch Sequence"), TEXT("Flip all five Panel 1 rockers to bring the cockpit online."));
	for (int32 Index = 0; Index < 5; ++Index)
	{
		Button(FString::Printf(TEXT("Station %d · mouse fallback"), Index + 1), [this, Index] { CockpitRocker(Index); });
	}
	Button(TEXT("Back"), [this] { LaunchPhase = ELaunchPhase::Idle; LaunchStations = 0; ShowOptions(); });
}

void ASpaceshipHUD::CockpitRocker(int32 Index)
{
	if (LaunchPhase != ELaunchPhase::Rockers || Index < 0 || Index >= 5) return;
	LaunchStations |= 1 << Index;
	if (LaunchStations == 31)
	{
		LaunchPhase = ELaunchPhase::Boot;
		LaunchPhaseStarted = FPlatformTime::Seconds();
		Heading(TEXT("Booting Up"));
	}
}

void ASpaceshipHUD::CockpitLaunch()
{
	if (LaunchPhase != ELaunchPhase::Ready) return;
	LaunchPhase = ELaunchPhase::Opening;
	StartFlight();
	if (!ActiveRun) LaunchPhase = ELaunchPhase::Idle;
}

void ASpaceshipHUD::CycleRadarRange()
{
	RadarPreset = (RadarPreset + 1) % 3;
}

void ASpaceshipHUD::UpdateRadarSliders(int32 Coarse, int32 Fine)
{
	if (LastRadarCoarse < 0 || FMath::Abs(Coarse - LastRadarCoarse) >= 40)
	{
		RadarPreset = FMath::Clamp(Coarse * 3 / 4096, 0, 2);
		LastRadarCoarse = Coarse;
	}
	if (LastRadarFine < 0 || FMath::Abs(Fine - LastRadarFine) >= 40)
	{
		RadarFine = FMath::Clamp(Fine / 4095.f, 0.f, 1.f);
		LastRadarFine = Fine;
	}
}

double ASpaceshipHUD::RadarRangeKm() const
{
	const double Base[] = {2500.0, 400000.0, 1600000000.0};
	return Base[RadarPreset] * (0.5 + RadarFine);
}

bool ASpaceshipHUD::IsCoPilotLampOn() const
{
	if (!bMainTravel) return bLampOn;
	if (!TravelIssue || !IsFlying()) return false;
	const auto& Effects = TravelIssue->GetObjectField(TEXT("initial_ship_updates"))->GetArrayField(TEXT("effects"));
	const auto Effect = Effects[0]->AsObject();
	const double Period = Effect->GetNumberField(TEXT("period_seconds"));
	return Period > 0 && FMath::Fmod(FPlatformTime::Seconds(), Period) < Period * Effect->GetNumberField(TEXT("duty_cycle"));
}

void ASpaceshipHUD::WriteDashboard(FJsonObject& State) const
{
	FString Message;
	switch (LaunchPhase)
	{
		case ELaunchPhase::Rockers: Message = TEXT("Initiate Launch Sequence"); break;
		case ELaunchPhase::Boot: Message = TEXT("Booting Up"); break;
		case ELaunchPhase::Ready: Message = TEXT("Launch"); break;
		case ELaunchPhase::Opening: Message = TEXT("Hangar Doors Opening"); break;
		default: Message = bSelectingGame ? TEXT("Game Selection") : FString(); break;
	}
	if (IsFlying())
	{
		Message = bMainTravel ? TravelStatus : TEXT("All Systems Normal");
	}
	State.SetStringField(TEXT("message"), Message);
	State.SetStringField(TEXT("action"), TravelIssue ? TravelIssue->GetStringField(TEXT("required_action_text")) : FString());
	State.SetNumberField(TEXT("stations"), LaunchStations);
	State.SetBoolField(TEXT("booting"), LaunchPhase == ELaunchPhase::Boot);
	State.SetNumberField(TEXT("hull"), 100);
	State.SetNumberField(TEXT("shields"), IsFlying() && VirtualAnalog.Contains(TEXT("P4 Rotary")) ? FMath::RoundToInt(VirtualAnalog.FindRef(TEXT("P4 Rotary")) * 100) : 100);
	State.SetNumberField(TEXT("radar_preset"), RadarPreset);
	State.SetNumberField(TEXT("radar_range_km"), RadarRangeKm());
	State.SetBoolField(TEXT("flight"), IsFlying());
	State.SetBoolField(TEXT("dashboard"), LaunchPhase == ELaunchPhase::Boot || LaunchPhase == ELaunchPhase::Ready || LaunchPhase == ELaunchPhase::Opening || IsFlying());
	const double Elapsed = FPlatformTime::Seconds() - LaunchPhaseStarted;
	bool bJumpPending = false;
	if (IsFlying())
	{
		if (const auto* PC = GetOwningPlayerController())
			if (const auto* Ship = Cast<ASpacePilotPawn>(PC->GetPawn()))
			{
				FJsonObject Solar; Ship->WriteSolarTelemetry(Solar);
				FString JumpState;
				bJumpPending = Solar.TryGetStringField(TEXT("jump_state"), JumpState) && JumpState == TEXT("armed");
			}
	}
	State.SetBoolField(TEXT("red_lamp"), (LaunchPhase == ELaunchPhase::Ready || bJumpPending) && FMath::Fmod(FPlatformTime::Seconds(), 1.0) < 0.5);
	TArray<TSharedPtr<FJsonValue>> Lights;
	for (int32 Index = 0; Index < 5; ++Index)
	{
		const bool bOn = LaunchPhase == ELaunchPhase::Rockers
			? Index == FMath::FloorToInt(Elapsed / 0.75) % 5
			: IsFlying() ? VirtualSwitches.FindRef(FString::Printf(TEXT("P1 Rocker %d"), Index + 1))
			: LaunchPhase == ELaunchPhase::Boot && Index == FMath::FloorToInt(Elapsed / 0.25) % 5;
		Lights.Add(MakeShared<FJsonValueBoolean>(bOn));
	}
	State.SetArrayField(TEXT("panel1"), Lights);
}

void ASpaceshipHUD::TickTravel(double Time)
{
	if (TravelIssue)
	{
		if (Time < PromptDeadline) return;
		TravelCooldownUntil = Time + TravelIssue->GetObjectField(TEXT("activation"))->GetNumberField(TEXT("cooldown_seconds"));
		TravelIssue.Reset();
	}
	if (Time >= TravelMessageUntil) TravelStatus = TEXT("All Systems Normal");
	if (!TravelCatalog || Crew.Num() < 2 || Time < NextPrompt || Time < TravelCooldownUntil || Time < TravelMessageUntil) return;
	const auto Scheduler = TravelCatalog->GetObjectField(TEXT("game_modes"))->GetObjectField(TEXT("main_travel"))->GetObjectField(TEXT("scheduler"));
	NextPrompt = Time + Scheduler->GetNumberField(TEXT("check_interval_seconds"));
	if (FMath::FRand() >= Scheduler->GetNumberField(TEXT("chance_per_check"))) return;
	for (const auto& Entry : TravelCatalog->GetArrayField(TEXT("states")))
	{
		const auto Issue = Entry->AsObject();
		// The release implements the relay task's output and action handlers.
		if (!Issue || Issue->GetStringField(TEXT("id")) != TEXT("signal_relay_reset_copilot_2_easy") || !SupportsRelay(*Issue)) continue;
		const auto& Modes = Issue->GetArrayField(TEXT("game_modes"));
		if (!Modes.ContainsByPredicate([](const auto& Mode) { return Mode->AsString() == TEXT("main_travel"); })) continue;
		const auto CrewRule = Issue->GetObjectField(TEXT("crew_requirements"))->GetObjectField(TEXT("co_pilot"));
		const int32 MinimumAge = CrewRule->GetIntegerField(TEXT("minimum_age_years"));
		const FString Level = CrewRule->GetStringField(TEXT("difficulty_at_minimum_age"));
		const int32 MinimumOffset = Level == TEXT("hard") ? 2 : Level == TEXT("medium") ? 1 : 0;
		const int32 Years = Age(*Crew[1]);
		if (Years < MinimumAge || 2 * Years + Difficulty[1] < 2 * MinimumAge + MinimumOffset) continue;
		const auto Timeout = Issue->GetObjectField(TEXT("resolution"))->GetObjectField(TEXT("timeout"));
		TravelIssue = Issue;
		TravelStatus = Issue->GetStringField(TEXT("display_message"));
		PromptDeadline = Time + Timeout->GetNumberField(TEXT("seconds"));
		++Prompts;
		break;
	}
}

void ASpaceshipHUD::LoadCockpitControls()
{
	FString Json;
	if (FFileHelper::LoadFileToString(Json, *FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Cockpit/Controls.json"))))
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), CockpitControls);
	if (CockpitControls && !CockpitControls->HasTypedField<EJson::Array>(TEXT("panels"))) CockpitControls.Reset();
}

void ASpaceshipHUD::SetCockpitLevel(const FString& Id, bool bOn, bool bChanged)
{
	VirtualSwitches.Add(Id, bOn);
	if (bChanged && Id.StartsWith(TEXT("P1 Rocker ")))
		CockpitRocker(FCString::Atoi(*Id.Right(1)) - 1);
}

void ASpaceshipHUD::PressCockpitControl(const FString& Id)
{
	if (Id == TEXT("P6 Large Button"))
	{
		DispatchCockpitAction(TEXT("launch"));
		return;
	}
	if (!IsFlying()) return;
	auto Toggle = [this](const FString& Lamp) { bool& On = DefaultLamps.FindOrAdd(Lamp); On = !On; };
	if (Id.StartsWith(TEXT("P2 Button ")))
		Toggle(TEXT("P2 Light ") + Id.Right(1));
	else if (Id.StartsWith(TEXT("P6 Button ")))
		Toggle(TEXT("P6 Light ") + Id.Right(1));
	else if (Id == TEXT("P5 Button 1"))
	{
		if (TravelIssue || (!bMainTravel && bLampOn)) PressCoPilotButton();
		else
		{
			const bool bOn = !DefaultLamps.FindRef(TEXT("P3 Light 1"));
			for (const TCHAR* Lamp : {TEXT("P3 Light 1"), TEXT("P3 Light 2"), TEXT("P3 Light 3"),
				TEXT("P5 Light 1.1"), TEXT("P5 Light 1.2"), TEXT("P5 Light 2.1"), TEXT("P5 Light 2.2")})
				DefaultLamps.Add(Lamp, bOn);
		}
	}
	else if (Id == TEXT("P5 Button 2") || Id == TEXT("P5 Button 3"))
		Toggle(FString::Printf(TEXT("P2 Light %d"), FMath::RandRange(1, 4)));
}

void ASpaceshipHUD::DispatchCockpitAction(const FString& Action, const FString& Value)
{
	if (Action == TEXT("control_level"))
	{
		TArray<FString> Parts;
		Value.ParseIntoArray(Parts, TEXT("|"));
		if (Parts.Num() == 3) SetCockpitLevel(Parts[0], Parts[1] == TEXT("1"), Parts[2] == TEXT("1"));
	}
	else if (Action == TEXT("control_press")) PressCockpitControl(Value);
	else if (Action == TEXT("control_analog"))
	{
		FString Id, ADC;
		if (Value.Split(TEXT("|"), &Id, &ADC)) VirtualAnalog.Add(Id, FMath::Clamp(FCString::Atoi(*ADC) / 4095.f, 0.f, 1.f));
	}
	else if (Action == TEXT("rocker")) CockpitRocker(FCString::Atoi(*Value));
	else if (Action == TEXT("launch"))
	{
		if (!IsFlying()) CockpitLaunch();
		else if (const auto* PC = GetOwningPlayerController())
			if (auto* Ship = Cast<ASpacePilotPawn>(PC->GetPawn())) Ship->ConfirmJump();
	}
	else if (Action == TEXT("copilot")) PressCoPilotButton();
	else if (Action == TEXT("radar_range") && IsFlying()) CycleRadarRange();
	else if (Action == TEXT("radar_sliders"))
	{
		FString Coarse, Fine;
		if (Value.Split(TEXT(","), &Coarse, &Fine))
			UpdateRadarSliders(FMath::Clamp(FCString::Atoi(*Coarse), 0, 4095), FMath::Clamp(FCString::Atoi(*Fine), 0, 4095));
	}
	else if (const auto* PC = GetOwningPlayerController())
	{
		if (auto* Ship = Cast<ASpacePilotPawn>(PC->GetPawn()))
		{
			if (Action == TEXT("throttle")) Ship->ApplyCockpitThrottle(FCString::Atoi(*Value) / 4095.f);
			else if (IsFlying())
			{
				if (Action == TEXT("select_jump")) Ship->SelectJump();
				else if (Action == TEXT("confirm_jump")) Ship->ConfirmJump();
				else if (Action == TEXT("next_target")) Ship->CycleJumpTarget();
			}
		}
	}
}

void ASpaceshipHUD::WriteLampOutputs(FJsonObject& State) const
{
	auto Lights = MakeShared<FJsonObject>();
	const bool bBoot = State.GetBoolField(TEXT("booting"));
	const bool bDashboard = State.GetBoolField(TEXT("dashboard"));
	const int32 Stations = State.GetIntegerField(TEXT("stations"));
	const auto& PromptLights = State.GetArrayField(TEXT("panel1"));
	const double Elapsed = FPlatformTime::Seconds() - LaunchPhaseStarted;
	TMap<FString, int32> BoardLampIndices;
	if (CockpitControls)
	{
		for (const auto& Panel : CockpitControls->GetArrayField(TEXT("panels")))
		{
			for (const auto& Entry : Panel->AsObject()->GetArrayField(TEXT("controls")))
			{
				const auto Control = Entry->AsObject();
				if (Control->GetStringField(TEXT("kind")) != TEXT("lamp")) continue;
				const FString Effect = Control->GetStringField(TEXT("effect"));
				int32 Index = 0;
				Control->TryGetNumberField(TEXT("index"), Index);
				int32& LampIndex = BoardLampIndices.FindOrAdd(Control->GetStringField(TEXT("board")));
				bool bOn = false;
				if (Effect == TEXT("launch_indicator")) bOn = PromptLights.IsValidIndex(Index) && PromptLights[Index]->AsBool();
				else if (Effect == TEXT("launch_lamp")) bOn = State.GetBoolField(TEXT("red_lamp"));
				else if (bBoot) bOn = FMath::Fmod(Elapsed + LampIndex * 0.11, 0.7) < 0.32;
				else if (Effect == TEXT("relay")) bOn = IsFlying() && (TravelIssue || (!bMainTravel && bLampOn) ? IsCoPilotLampOn() : VirtualSwitches.FindRef(TEXT("P5 Rocker 1")));
				else if (Effect == TEXT("station"))
				{
					const FString Id = Control->GetStringField(TEXT("id"));
					if (IsFlying())
						bOn = Id.StartsWith(TEXT("P4 Light")) ? VirtualSwitches.FindRef(TEXT("P4 Rocker 1")) : DefaultLamps.FindRef(Id);
					else bOn = !bDashboard && (Stations & (1 << Index));
				}
				++LampIndex;
				Lights->SetBoolField(Control->GetStringField(TEXT("id")), bOn);
			}
		}
	}
	State.SetObjectField(TEXT("lamp_outputs"), Lights);
}
