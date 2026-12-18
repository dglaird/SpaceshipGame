#include "SpaceshipHUD.h"
#include "SpacePilotPawn.h"
#include "Dom/JsonObject.h"
#include "GameFramework/PlayerController.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SLeafWidget.h"

namespace
{
	struct FRadarSnapshot
	{
		bool bVisible = false;
		double Range = 400000;
		double Gain = 1.0;
		FVector Position = FVector::ZeroVector;
		TArray<TPair<FString, FVector>> Contacts;
		FString Location, Target, JumpState;
		double JumpDistance = 0;
	};

	class SCockpitRadar : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SCockpitRadar) {}
		SLATE_END_ARGS()

		void Construct(const FArguments&, TFunction<FRadarSnapshot()> InSnapshot)
		{
			Snapshot = MoveTemp(InSnapshot);
		}

		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(640, 480); }
		virtual bool ComputeVolatility() const override { return true; }

		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
			FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FVector2D Size = Geometry.GetLocalSize();
			const FLinearColor Background(0.002, 0.010, 0.005);
			const FLinearColor Grid(0.035, 0.19, 0.08);
			const FLinearColor Green(0.18, 0.82, 0.30);
			const FLinearColor Bright(0.64, 1.0, 0.57);
			const auto Box = [&](FVector2D At, FVector2D Extent, FLinearColor Color, int32 Offset = 0)
			{
				FSlateDrawElement::MakeBox(Elements, Layer + Offset,
					Geometry.ToPaintGeometry(Extent, FSlateLayoutTransform(At)),
					FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, Color);
			};
			const auto Line = [&](const TArray<FVector2D>& Points, FLinearColor Color, float Thickness = 1.f, int32 Offset = 1)
			{
				FSlateDrawElement::MakeLines(Elements, Layer + Offset, Geometry.ToPaintGeometry(), Points,
					ESlateDrawEffect::None, Color, true, Thickness);
			};
			const auto Text = [&](const FString& Label, FVector2D At, int32 FontSize, FLinearColor Color)
			{
				FSlateDrawElement::MakeText(Elements, Layer + 4, Geometry.ToPaintGeometry(
					FVector2D(1, 1), FSlateLayoutTransform(At)), Label,
					FCoreStyle::GetDefaultFontStyle(TEXT("Mono"), FontSize), ESlateDrawEffect::None, Color);
			};
			Box(FVector2D::ZeroVector, Size, Background);
			const FRadarSnapshot Data = Snapshot();
			if (!Data.bVisible || Size.X < 140 || Size.Y < 140) return Layer + 4;

			const double S = FMath::Clamp(FMath::Min(Size.X / 760.0, Size.Y / 480.0), 0.62, 2.0);
			const double Padding = 20 * S, Header = 52 * S, Footer = 70 * S;
			const FVector2D Center(Size.X * 0.5, Header + (Size.Y - Header - Footer) * 0.5);
			const double Radius = FMath::Max(25., FMath::Min(Size.X * 0.42, (Size.Y - Header - Footer) * 0.46));
			const auto Point = [&](double Angle, double R)
			{
				return Center + FVector2D(FMath::Sin(Angle), -FMath::Cos(Angle)) * R;
			};

			for (int32 Index = -3; Index <= 3; ++Index)
			{
				const double Delta = Radius * Index / 3.;
				Line({FVector2D(Center.X + Delta, Center.Y - Radius), FVector2D(Center.X + Delta, Center.Y + Radius)}, Grid);
				Line({FVector2D(Center.X - Radius, Center.Y + Delta), FVector2D(Center.X + Radius, Center.Y + Delta)}, Grid);
			}
			const double Sweep = FMath::Fmod(FPlatformTime::Seconds() * PI * 0.5, 2 * PI);
			for (int32 Step = 0; Step < 42; ++Step)
			{
				const double Angle = Sweep - Step * PI / 180.0;
				Line({Center, Point(Angle, Radius)}, FLinearColor(0.09, 0.75, 0.16, 0.30 * Data.Gain * (1.0 - Step / 42.0)), 2.0f, 2);
			}
			for (int32 Ring = 1; Ring <= 4; ++Ring)
			{
				TArray<FVector2D> Circle;
				for (int32 I = 0; I <= 120; ++I) Circle.Add(Point(2 * PI * I / 120, Radius * Ring / 4));
				Line(Circle, Ring == 4 ? Green : Grid * 1.7, Ring == 4 ? 2.2f : 1.1f, 3);
			}
			for (int32 Bearing = 0; Bearing < 360; Bearing += 5)
			{
				const double Angle = FMath::DegreesToRadians(static_cast<double>(Bearing));
				Line({Point(Angle, Radius), Point(Angle, Radius - (Bearing % 30 == 0 ? 9 : 4) * S)}, Green, 1, 3);
				if (Bearing % 45 == 0)
				{
					const FVector2D At = Point(Angle, Radius + 12 * S);
					Text(FString::Printf(TEXT("%03d"), Bearing), At - FVector2D(10 * S, 6 * S), FMath::RoundToInt(9 * S), Green);
				}
			}
			Line({Point(0, Radius), Point(PI, Radius)}, Grid * 2, 1, 3);
			Line({Point(PI / 2, Radius), Point(PI * 1.5, Radius)}, Grid * 2, 1, 3);
			Line({Center, Point(Sweep, Radius)}, Bright, 1.6f, 3);
			const double Mark = 7 * S;
			Line({Center + FVector2D(0, -Mark), Center + FVector2D(-Mark, Mark),
				Center + FVector2D(0, Mark * 0.5), Center + FVector2D(Mark, Mark), Center + FVector2D(0, -Mark)}, Bright, 2, 3);

			TArray<FVector2D> Labels;
			for (const auto& Contact : Data.Contacts)
			{
				if (Contact.Value.Length() > Data.Range) continue;
				const FVector2D At = Center + FVector2D(Contact.Value.X, -Contact.Value.Y) * (Radius / Data.Range);
				const FLinearColor Tint = Contact.Key == Data.Target ? Bright : Green;
				Box(At - FVector2D(3 * S), FVector2D(6 * S), Tint, 3);
				FVector2D LabelAt = At + FVector2D(7 * S, -13 * S);
				if (LabelAt.X + 75 * S > Size.X - Padding) LabelAt.X -= 80 * S;
				for (const FVector2D& Other : Labels)
					if (FMath::Abs(LabelAt.X - Other.X) < 70 * S && FMath::Abs(LabelAt.Y - Other.Y) < 14 * S)
						LabelAt.Y = Other.Y + 14 * S;
				Labels.Add(LabelAt);
				Text(Contact.Key, LabelAt, FMath::RoundToInt(10 * S), Tint);
			}
			Text(TEXT("NAVIGATION RADAR"), FVector2D(Padding, 18 * S), FMath::RoundToInt(14 * S), Bright);
			Text(FString::Printf(TEXT("RANGE %.0f km"), Data.Range), FVector2D(Size.X * 0.55, 18 * S), FMath::RoundToInt(11 * S), Green);
			const double Y = Size.Y - Footer + 12 * S;
			Text(FString::Printf(TEXT("%s  >  %s    %.0f km   %s"), *Data.Location, *Data.Target, Data.JumpDistance, *Data.JumpState.ToUpper()),
				FVector2D(Padding, Y), FMath::RoundToInt(11 * S), Bright);
			Text(FString::Printf(TEXT("X %.0f   Y %.0f   Z %.0f km"), Data.Position.X, Data.Position.Y, Data.Position.Z),
				FVector2D(Padding, Y + 22 * S), FMath::RoundToInt(10 * S), Green);
			return Layer + 4;
		}

	private:
		TFunction<FRadarSnapshot()> Snapshot;
	};
}

TSharedRef<SWidget> ASpaceshipHUD::MakeRadarWidget()
{
	return SNew(SCockpitRadar, [this]
	{
		FRadarSnapshot Snapshot;
		Snapshot.bVisible = IsFlying() || (LaunchStations & 2) || LaunchPhase == ELaunchPhase::Boot || LaunchPhase == ELaunchPhase::Ready;
		Snapshot.Range = RadarRangeKm();
		if (const float* Dial = VirtualAnalog.Find(TEXT("P5 Rotary"))) Snapshot.Gain = 0.25 + 0.75 * *Dial;
		if (const auto* PC = GetOwningPlayerController())
			if (const auto* Ship = Cast<ASpacePilotPawn>(PC->GetPawn()))
			{
				Ship->RadarContacts(Snapshot.Position, Snapshot.Contacts);
				FJsonObject State; Ship->WriteSolarTelemetry(State);
				State.TryGetStringField(TEXT("location"), Snapshot.Location);
				State.TryGetStringField(TEXT("jump_target"), Snapshot.Target);
				State.TryGetStringField(TEXT("jump_state"), Snapshot.JumpState);
				State.TryGetNumberField(TEXT("jump_distance_km"), Snapshot.JumpDistance);
			}
		return Snapshot;
	});
}
