#include "SpaceshipHUD.h"

#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "GenericPlatform/GenericApplication.h"
#include "SpacePilotPawn.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	class FDesktopCockpitInput final : public IInputProcessor
	{
	public:
		explicit FDesktopCockpitInput(ASpaceshipHUD& InHUD) : HUD(&InHUD) {}
		void Tick(float, FSlateApplication&, TSharedRef<ICursor>) override {}

		bool HandleKeyDownEvent(FSlateApplication&, const FKeyEvent& Event) override
		{
			return !Event.IsRepeat() && HUD.IsValid() && HUD->HandleDesktopCockpitKey(Event.GetKey());
		}

	private:
		TWeakObjectPtr<ASpaceshipHUD> HUD;
	};
}

void ASpaceshipHUD::ConfigureDesktopCockpit()
{
	if (!FSlateApplication::IsInitialized()) return;
	FDisplayMetrics Metrics;
	FDisplayMetrics::RebuildDisplayMetrics(Metrics);
	const auto& Work = Metrics.PrimaryDisplayWorkAreaRect;
	const FVector2D Origin(Work.Left + 10, Work.Top + 28);
	const double Width = FMath::Max(800., static_cast<double>(Work.Right - Work.Left) - 34);
	const double Height = FMath::Max(520., static_cast<double>(Work.Bottom - Work.Top) - 68);
	const double LeftWidth = Width * .48;
	const double TopHeight = Height * .54;
	const auto GameWindow = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWindow() : nullptr;
	if (GameWindow)
	{
		GameWindow->SetWindowMode(EWindowMode::Windowed);
		GameWindow->ReshapeWindow(Origin, FVector2D(LeftWidth, TopHeight));
	}

	ConsoleWindow = SNew(SWindow).Title(FText::FromString(TEXT("Crew selection")))
		.AutoCenter(EAutoCenter::None).ScreenPosition(Origin + FVector2D(0, TopHeight + 34))
		.ClientSize(FVector2D(LeftWidth, Height - TopHeight - 36)).FocusWhenFirstShown(false);
	RadarWindow = SNew(SWindow).Title(FText::FromString(TEXT("Navigation radar")))
		.AutoCenter(EAutoCenter::None).ScreenPosition(Origin + FVector2D(LeftWidth + 12, 0))
		.ClientSize(FVector2D(Width - LeftWidth - 12, TopHeight)).FocusWhenFirstShown(false)
		[
			SNew(SBorder).HAlign(HAlign_Center).VAlign(VAlign_Center)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(0.005f, 0.015f, 0.025f))
			[
				SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle(TEXT("Mono"), 10))
				.ColorAndOpacity(FLinearColor(0.70f, 0.94f, 1.0f))
				.Text_Lambda([this] { return DesktopDisplayText(0); })
			]
		];
	FSlateApplication::Get().AddWindow(RadarWindow.ToSharedRef());

	TSharedRef<SVerticalBox> Panels = SNew(SVerticalBox);
	Panels->AddSlot().AutoHeight().Padding(8)
		[SNew(STextBlock).Text(FText::FromString(TEXT("Cockpit dashboard")))
		.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 17))];
	if (CockpitControls)
	{
		for (const auto& Value : CockpitControls->GetArrayField(TEXT("panels")))
		{
			const auto Panel = Value->AsObject();
			const int32 Number = Panel->GetIntegerField(TEXT("number"));
			TSharedRef<SVerticalBox> Section = SNew(SVerticalBox);
			Section->AddSlot().AutoHeight().Padding(0, 4)
				[SNew(STextBlock).Text(FText::AsNumber(Number)).Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 14))];
			for (const auto& Screen : Panel->GetArrayField(TEXT("screens")))
			{
				const FString Name = Screen->AsString();
				const int32 Display = Name == TEXT("touchscreen") ? 1 : Name == TEXT("message") ? 2 : Name == TEXT("flight") ? 3 : 4;
				Section->AddSlot().AutoHeight().Padding(0, 4)
					[SNew(STextBlock).Text_Lambda([this, Display] { return DesktopDisplayText(Display); })
					.ColorAndOpacity(FLinearColor(0.57f, 0.91f, 1.f)).AutoWrapText(true)];
			}

			auto Controls = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(5, 5));
			for (const auto& Entry : Panel->GetArrayField(TEXT("controls")))
			{
				const auto Control = Entry->AsObject();
				const FString Id = Control->GetStringField(TEXT("id"));
				const FString Label = Control->GetStringField(TEXT("label"));
				const FString Kind = Control->GetStringField(TEXT("kind"));
				FString Action;
				Control->TryGetStringField(TEXT("action"), Action);
				int32 Index = 0;
				Control->TryGetNumberField(TEXT("index"), Index);
				if (Kind == TEXT("lamp"))
				{
					Controls->AddSlot()
						[SNew(STextBlock).Text(FText::FromString(Label))
						.ColorAndOpacity_Lambda([this, Id] {
							return FSlateColor(VirtualLamp(Id) ? FLinearColor(0.52f, 1.0f, 0.65f) : FLinearColor(0.45f, 0.48f, 0.51f));
						})];
				}
				else if (Kind == TEXT("analog"))
				{
					Section->AddSlot().AutoHeight().Padding(0, 3)
						[SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
						[SNew(STextBlock).Text(FText::FromString(Label))]
						+ SHorizontalBox::Slot().FillWidth(1)
						[SNew(SSlider).Value_Lambda([this, Id]
						{
							if (Id == TEXT("P6 Slider"))
								if (const auto* PC = GetOwningPlayerController())
									if (const auto* Ship = Cast<ASpacePilotPawn>(PC->GetPawn())) return Ship->GetThrottle();
							return VirtualAnalog.FindRef(Id);
						}).OnValueChanged_Lambda([this, Id](float Analog) { SetVirtualAnalog(Id, Analog); })]
						+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0, 0, 0)
						[SNew(STextBlock).Text_Lambda([this, Id] { return FText::AsPercent(VirtualAnalog.FindRef(Id)); })]];
				}
				else
				{
					Controls->AddSlot()
						[SNew(SButton).ToolTipText(FText::FromString(Action.IsEmpty() ? TEXT("No gameplay action assigned yet") : Label))
						.Text_Lambda([this, Id, Label, Kind] {
							return FText::FromString(Kind == TEXT("rocker")
								? Label + (VirtualSwitches.FindRef(Id) ? TEXT(" · UP") : TEXT(" · DOWN")) : Label);
						})
						.OnClicked_Lambda([this, Id, Kind, Action, Index] {
							if (Kind == TEXT("rocker")) SetVirtualSwitch(Id, Action, Index);
							else if (!Action.IsEmpty()) DispatchCockpitAction(Action);
							return FReply::Handled();
						})];
				}
			}
			Section->AddSlot().AutoHeight().Padding(0, 2)[Controls];
			Panels->AddSlot().AutoHeight().Padding(8, 4)
				[SNew(SBorder).Padding(8)[Section]];
		}
	}
	else
	{
		Panels->AddSlot().AutoHeight().Padding(8)
			[SNew(STextBlock).Text(FText::FromString(TEXT("Could not load Cockpit/Controls.json")))];
	}
	DashboardWindow = SNew(SWindow).Title(FText::FromString(TEXT("Dashboard simulator")))
		.AutoCenter(EAutoCenter::None).ScreenPosition(Origin + FVector2D(LeftWidth + 12, TopHeight + 34))
		.ClientSize(FVector2D(Width - LeftWidth - 12, Height - TopHeight - 36)).FocusWhenFirstShown(false)
		[SNew(SScrollBox) + SScrollBox::Slot()[Panels]];
	FSlateApplication::Get().AddWindow(DashboardWindow.ToSharedRef());

	DesktopInput = MakeShared<FDesktopCockpitInput>(*this);
	FSlateApplication::Get().RegisterInputPreProcessor(DesktopInput);
}

FText ASpaceshipHUD::DesktopDisplayText(int32 Display) const
{
	const auto* PC = GetOwningPlayerController();
	const auto* Ship = PC ? Cast<ASpacePilotPawn>(PC->GetPawn()) : nullptr;
	FJsonObject State;
	WriteDashboard(State);
	const int32 Stations = State.GetIntegerField(TEXT("stations"));
	const bool bDashboard = State.GetBoolField(TEXT("dashboard"));
	switch (Display)
	{
		case 0:
			return Ship && (bDashboard || (Stations & 2)) ? FText::FromString(Ship->RadarText(RadarRangeKm())) : FText::GetEmpty();
		case 1:
		{
			if (!Ship || !(bDashboard || (Stations & 2))) return FText::GetEmpty();
			Ship->WriteSolarTelemetry(State);
			FString Destination, JumpState;
			State.TryGetStringField(TEXT("jump_target"), Destination);
			State.TryGetStringField(TEXT("jump_state"), JumpState);
			return FText::FromString(FString::Printf(TEXT("NAVIGATION\nRadar range  %.0f km  [Z]\n%s  %s\n[N] Target    [J] Arm    [Return] Confirm\n[C] Co-pilot button"), RadarRangeKm(), *Destination, *JumpState));
		}
		case 2:
		{
			const FString Message = State.GetStringField(TEXT("message"));
			const FString Action = State.GetStringField(TEXT("action"));
			FString Lines = Action.IsEmpty() ? Message : Message + TEXT("\n") + Action + TEXT("  [C]");
			if (LaunchPhase == ELaunchPhase::Rockers)
			{
				Lines += TEXT("\n");
				const auto& Lights = State.GetArrayField(TEXT("panel1"));
				for (int32 Index = 0; Index < Lights.Num(); ++Index)
					Lines += FString::Printf(TEXT("%d:%s  "), Index + 1, (Stations & (1 << Index)) ? TEXT("+") :
						Lights[Index]->AsBool() ? TEXT("*") : TEXT("-"));
			}
			else if (LaunchPhase == ELaunchPhase::Ready) Lines += TEXT("\n[Return] Launch");
			return FText::FromString(Lines);
		}
		case 3:
			return Ship && (bDashboard || (Stations & 8))
				? FText::FromString(FString::Printf(TEXT("SPEED %.3f km/s\nTHROTTLE %.0f%%  [Q/E]\nFLIGHT RANGE %d  [[/]]"),
					Ship->GetSpeed() / 100000.0, Ship->GetThrottle() * 100, Ship->GetFlightRange())) : FText::GetEmpty();
		case 4:
			return bDashboard || (Stations & 4) ? FText::FromString(FString::Printf(TEXT("HULL %d%%\nSHIELDS %d%%"),
				State.GetIntegerField(TEXT("hull")), State.GetIntegerField(TEXT("shields")))) : FText::GetEmpty();
		default:
			return FText::GetEmpty();
	}
}

void ASpaceshipHUD::SetVirtualSwitch(const FString& Id, const FString& Action, int32 Index)
{
	bool& Position = VirtualSwitches.FindOrAdd(Id);
	Position = !Position;
	if (!Action.IsEmpty()) DispatchCockpitAction(Action, FString::FromInt(Index));
}

void ASpaceshipHUD::SetVirtualAnalog(const FString& Id, float Value)
{
	VirtualAnalog.Add(Id, Value);
	const auto ADC = [this](const TCHAR* Name) { return FMath::RoundToInt(4095 * VirtualAnalog.FindRef(Name)); };
	if (Id == TEXT("P5 Slider 1") || Id == TEXT("P5 Slider 2"))
		DispatchCockpitAction(TEXT("radar_sliders"), FString::Printf(TEXT("%d,%d"), ADC(TEXT("P5 Slider 1")), ADC(TEXT("P5 Slider 2"))));
	else if (Id == TEXT("P6 Slider"))
		DispatchCockpitAction(TEXT("throttle"), FString::FromInt(ADC(TEXT("P6 Slider"))));
}

bool ASpaceshipHUD::VirtualLamp(const FString& Id) const
{
	const TSharedPtr<FJsonObject>* Lights = nullptr;
	bool bOn = false;
	return LampFrame && LampFrame->TryGetObjectField(TEXT("lamp_outputs"), Lights) &&
		(*Lights)->TryGetBoolField(Id, bOn) && bOn;
}

bool ASpaceshipHUD::HandleDesktopCockpitKey(FKey Key)
{
	if (LaunchPhase == ELaunchPhase::Rockers)
	{
		const FKey RockerKeys[] = {EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five};
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(RockerKeys); ++Index)
		{
			if (Key != RockerKeys[Index]) continue;
			SetVirtualSwitch(FString::Printf(TEXT("P1 Rocker %d"), Index + 1), TEXT("rocker"), Index);
			return true;
		}
	}
	if (LaunchPhase == ELaunchPhase::Ready && Key == EKeys::Enter)
	{
		DispatchCockpitAction(TEXT("launch"));
		return true;
	}
	if (!IsFlying()) return false;
	const TCHAR* Action = Key == EKeys::C ? TEXT("copilot") : Key == EKeys::Z ? TEXT("radar_range") :
		Key == EKeys::N ? TEXT("next_target") : Key == EKeys::J ? TEXT("select_jump") :
		Key == EKeys::Enter ? TEXT("confirm_jump") : nullptr;
	if (!Action) return false;
	DispatchCockpitAction(Action);
	return true;
}
