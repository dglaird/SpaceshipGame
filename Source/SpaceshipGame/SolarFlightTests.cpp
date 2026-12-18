#if WITH_DEV_AUTOMATION_TESTS
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "SolarFlightScene.h"
#include "SpacePilotPawn.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSolarFlightAutomationTest, "Spaceship.Solar.FlightAndTelemetry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSolarFlightAutomationTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Test world"), World)) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };

	auto* Ship = World->SpawnActor<ASpacePilotPawn>();
	if (!TestNotNull(TEXT("Pilot pawn"), Ship)) return false;
	Ship->PrepareCrewFlight(1.0f, 1.8f, true);
	if (!TestTrue(TEXT("Solar scene created"), Ship->HasSolarFlight())) return false;
	const auto Read = [Ship]
	{
		auto State = MakeShared<FJsonObject>();
		Ship->WriteSolarTelemetry(*State);
		return State;
	};
	auto Earth = Read();
	TestEqual(TEXT("Start near Earth"), Earth->GetStringField(TEXT("location")), FString(TEXT("Earth")));
	TestTrue(TEXT("Earth arrival is a close orbital view"), FMath::IsNearlyEqual(Earth->GetNumberField(TEXT("altitude_km")), 1600.0, 1.0));
	TestEqual(TEXT("Initial range"), Earth->GetIntegerField(TEXT("speed_range")), 1);
	TestTrue(TEXT("Earth to Saturn is about 1.27 billion km"), FMath::IsNearlyEqual(Earth->GetNumberField(TEXT("jump_distance_km")), 1.2708e9, 1.0e5));

	const double EarthFlare = Ship->SolarScene->SunFlareScale();
	TestTrue(TEXT("Sun is visible at Earth arrival"), Ship->SolarScene->SunVisibility() > 0.99);

	Ship->AdjustSpeedRange(-100);
	TestEqual(TEXT("Range clamps at one"), Read()->GetIntegerField(TEXT("speed_range")), 1);
	Ship->AdjustSpeedRange(100);
	TestEqual(TEXT("Range clamps at ten"), Read()->GetIntegerField(TEXT("speed_range")), 10);
	const FVector EarthToShip = Ship->SolarScene->PositionKm() - ASolarFlightScene::EarthKm;
	const FVector Outward = FVector(EarthToShip.X, -EarthToShip.Y, EarthToShip.Z);
	Ship->SetActorRotation(FVector::CrossProduct(FVector::UpVector, Outward).Rotation());
	Ship->Throttle = 1;
	const FVector Start = Ship->SolarScene->PositionKm();
	for (int32 Frame = 0; Frame < 600; ++Frame) Ship->Tick(1.0f / 60);
	const auto Moving = Read();
	TestTrue(TEXT("Speed is reported in km/s"), Moving->GetNumberField(TEXT("speed_km_s")) > 480 &&
		Moving->GetNumberField(TEXT("speed_km_s")) <= 500);
	TestTrue(TEXT("Acceleration is reported in km/s squared"), Moving->GetNumberField(TEXT("accel_km_s2")) > 0 &&
		Moving->GetNumberField(TEXT("accel_km_s2")) < 10);
	TestTrue(TEXT("Position advances by real kilometers"), FVector::Dist(Start, Ship->SolarScene->PositionKm()) > 3000);

	const FVector Prior = Ship->SolarScene->PositionKm();
	TestFalse(TEXT("Outer boundary rejects displacement"), Ship->SolarScene->Move(FVector(2e6, 0, 0), 0));
	TestTrue(TEXT("Rejected move keeps position"), Ship->SolarScene->PositionKm().Equals(Prior));

	Ship->ConfirmJump();
	TestFalse(TEXT("Unarmed jump is rejected"), Ship->IsInSlipSpace());
	Ship->SelectJump();
	TestEqual(TEXT("Arm command reflected in telemetry"), Read()->GetStringField(TEXT("jump_state")), FString(TEXT("armed")));
	Ship->ConfirmJump();
	TestTrue(TEXT("Jump enters slip-space"), Ship->IsInSlipSpace());
	Ship->Tick(1.3f);
	TestEqual(TEXT("Jump arrives at Saturn"), Read()->GetStringField(TEXT("location")), FString(TEXT("Saturn")));
	const double SaturnFlare = Ship->SolarScene->SunFlareScale();
	TestTrue(TEXT("Saturn flare stays visible at reduced strength"), SaturnFlare > 0.2 && SaturnFlare < EarthFlare * 0.45);
	Ship->Tick(1.2f);
	TestFalse(TEXT("Slip-space ends"), Ship->IsInSlipSpace());
	TestTrue(TEXT("Saturn's solar distance exceeds one billion km"), Read()->GetNumberField(TEXT("sun_distance_km")) > 1e9);
	Ship->SelectJump();
	Ship->ConfirmJump();
	Ship->Tick(2.5f);
	TestEqual(TEXT("Return jump arrives at Earth"), Read()->GetStringField(TEXT("location")), FString(TEXT("Earth")));
	Ship->CycleJumpTarget();
	TestEqual(TEXT("Moon is selectable"), Read()->GetStringField(TEXT("jump_target")), FString(TEXT("Moon")));
	TestTrue(TEXT("Lunar jump uses hundreds of thousands of kilometers"), Read()->GetNumberField(TEXT("jump_distance_km")) > 360000 &&
		Read()->GetNumberField(TEXT("jump_distance_km")) < 410000);
	Ship->SelectJump();
	Ship->ConfirmJump();
	Ship->Tick(2.5f);
	TestEqual(TEXT("Moon jump arrives in lunar orbit"), Read()->GetStringField(TEXT("location")), FString(TEXT("Moon")));
	const FVector EarthDirection = (Ship->SolarScene->BodyLabelPosition(ESolarDestination::Earth) - Ship->GetActorLocation()).GetSafeNormal();
	TestTrue(TEXT("Earth is in the Moon arrival view"), FVector::DotProduct(Ship->GetActorForwardVector(), EarthDirection) > 0.85);
	TestTrue(TEXT("Moon flare is close to Earth strength"), FMath::IsNearlyEqual(Ship->SolarScene->SunFlareScale(), EarthFlare, 0.01));
	Ship->CycleJumpTarget();
	Ship->CycleJumpTarget();
	TestEqual(TEXT("Mars is selectable"), Read()->GetStringField(TEXT("jump_target")), FString(TEXT("Mars")));
	Ship->SelectJump();
	Ship->ConfirmJump();
	Ship->Tick(2.5f);
	TestEqual(TEXT("Mars arrival"), Read()->GetStringField(TEXT("location")), FString(TEXT("Mars")));
	TestTrue(TEXT("Mars arrival altitude"), FMath::IsNearlyEqual(Read()->GetNumberField(TEXT("altitude_km")), 3500.0, 1.0));
	for (int32 Count = 0; Count < 3; ++Count) Ship->CycleJumpTarget();
	TestEqual(TEXT("Venus is selectable"), Read()->GetStringField(TEXT("jump_target")), FString(TEXT("Venus")));
	Ship->SelectJump();
	Ship->ConfirmJump();
	Ship->Tick(2.5f);
	TestEqual(TEXT("Venus arrival"), Read()->GetStringField(TEXT("location")), FString(TEXT("Venus")));
	TestTrue(TEXT("Venus arrival altitude"), FMath::IsNearlyEqual(Read()->GetNumberField(TEXT("altitude_km")), 3500.0, 1.0));
	Ship->SetSolarDestination(ESolarDestination::Earth);
	const FVector NightSide = ASolarFlightScene::EarthKm + ASolarFlightScene::EarthKm.GetSafeNormal() * 25000.0;
	const FVector Delta = NightSide - Ship->SolarScene->PositionKm();
	TestTrue(TEXT("Night-side position is inside the flight area"), Ship->SolarScene->Move(FVector(Delta.X, -Delta.Y, Delta.Z), 0));
	TestTrue(TEXT("Earth blocks the flare on the night side"), Ship->SolarScene->SunVisibility() < 0.01);
	Ship->PrepareCrewFlight(1.0f, 1.8f, false);
	TestFalse(TEXT("Test flight releases the Solar System scene"), Ship->HasSolarFlight());
	return true;
}
#endif
