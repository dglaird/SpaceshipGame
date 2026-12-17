#include "SpaceshipHUD.h"

#include "CrewWorkbook.h"
#include "SpacePilotPawn.h"
#include "Dom/JsonObject.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/IInputProcessor.h"
#include "GameFramework/PlayerController.h"
#include "GenericPlatform/GenericApplication.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "Styling/CoreStyle.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Misc/SecureHash.h"
#include "Serialization/JsonSerializer.h"
#include "SQLiteDatabase.h"
#include "SQLitePreparedStatement.h"
#include "Styling/SlateBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Texture2D.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	const TCHAR* Roles[] = { TEXT("Pilot"), TEXT("Co-Pilot"), TEXT("Engineer") };
	const TCHAR* Levels[] = { TEXT("Easier"), TEXT("Standard"), TEXT("Harder") };
	FText Txt(const FString& Value) { return FText::FromString(Value); }
	const FLinearColor Ice(0.70f, 0.94f, 1.0f);
	const FLinearColor Muted(0.49f, 0.66f, 0.77f);
	const FSlateRoundedBoxBrush Shell(FLinearColor(0.012f, 0.030f, 0.055f), 18.0f,
		FLinearColor(0.09f, 0.25f, 0.35f), 1.0f);
	const FSlateRoundedBoxBrush Station(FLinearColor(0.024f, 0.063f, 0.095f), 8.0f,
		FLinearColor(0.075f, 0.19f, 0.26f), 1.0f);
	const FSlateRoundedBoxBrush SelectedStation(FLinearColor(0.025f, 0.13f, 0.19f), 8.0f,
		FLinearColor(0.20f, 0.72f, 0.90f), 1.0f);
	const FSlateRoundedBoxBrush Callsign(FLinearColor(0.025f, 0.17f, 0.24f), 8.0f);
	const FSlateRoundedBoxBrush Header(FLinearColor(0.014f, 0.060f, 0.10f), 12.0f);

	const FButtonStyle& ConsoleButton(bool bPrimary)
	{
		static const FButtonStyle Standard = FButtonStyle()
			.SetNormal(FSlateRoundedBoxBrush(FLinearColor(0.035f, 0.083f, 0.13f), 8.0f))
			.SetHovered(FSlateRoundedBoxBrush(FLinearColor(0.05f, 0.17f, 0.24f), 8.0f, Ice, 1.0f))
			.SetPressed(FSlateRoundedBoxBrush(FLinearColor(0.03f, 0.12f, 0.19f), 8.0f))
			.SetDisabled(FSlateRoundedBoxBrush(FLinearColor(0.026f, 0.043f, 0.066f), 8.0f));
		static const FButtonStyle Primary = FButtonStyle()
			.SetNormal(FSlateRoundedBoxBrush(FLinearColor(0.02f, 0.30f, 0.44f), 8.0f))
			.SetHovered(FSlateRoundedBoxBrush(FLinearColor(0.025f, 0.43f, 0.57f), 8.0f, Ice, 1.0f))
			.SetPressed(FSlateRoundedBoxBrush(FLinearColor(0.02f, 0.21f, 0.32f), 8.0f));
		return bPrimary ? Primary : Standard;
	}

	bool DifficultyLocked(const FJsonObject& Profile, int32 Seat)
	{
		bool bLocked = false;
		Profile.TryGetBoolField(FString(Roles[Seat]) + TEXT("Locked"), bLocked);
		return bLocked;
	}

	FString Now() { return FDateTime::UtcNow().ToIso8601(); }
	FString NewId() { return FGuid::NewGuid().ToString(EGuidFormats::Digits); }
	FString PinHash(const FString& Salt, const FString& Pin)
	{
		const FTCHARToUTF8 Bytes(*(Salt + Pin));
		FSHAHash Hash;
		FSHA1::HashBuffer(Bytes.Get(), Bytes.Length(), Hash.Hash);
		for (int32 Round = 0; Round < 10000; ++Round)
		{
			FSHAHash Next;
			FSHA1::HashBuffer(Hash.Hash, sizeof(Hash.Hash), Next.Hash);
			Hash = Next;
		}
		return Hash.ToString();
	}

	bool Birthday(const FString& Text, FDateTime& Date)
	{
		return Text.Len() == 10 && FDateTime::ParseIso8601(*(Text + TEXT("T00:00:00Z")), Date)
			&& Date.ToIso8601().Left(10) == Text && Date.GetDate() <= FDateTime::Now().GetDate();
	}

	TSharedRef<FJsonObject> MakeProfile(const FString& Name, const FString& Birth)
	{
		const auto Profile = MakeShared<FJsonObject>();
		Profile->SetStringField(TEXT("id"), NewId());
		Profile->SetStringField(TEXT("name"), Name);
		Profile->SetStringField(TEXT("birthday"), Birth);
		Profile->SetStringField(TEXT("created"), Now());
		Profile->SetBoolField(TEXT("archived"), false);
		for (int32 Seat = 0; Seat < 3; ++Seat) Profile->SetNumberField(Roles[Seat], 1);
		return Profile;
	}

	FString Json(const TSharedRef<FJsonObject>& Object)
	{
		FString Result;
		FJsonSerializer::Serialize(Object, TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Result));
		return Result;
	}
}

bool ASpaceshipHUD::Save()
{
	if (!Database) return false;
	FSQLiteDatabase Db;
	if (!Db.Open(*FPaths::Combine(Storage, TEXT("Crew.sqlite3")))) return false;
	bool bSaved = false;
	{
		FSQLitePreparedStatement Statement;
		bSaved = Statement.Create(Db, TEXT("INSERT INTO crew_state(id, payload) VALUES(1, ?) ON CONFLICT(id) DO UPDATE SET payload=excluded.payload"))
			&& Statement.SetBindingValueByIndex(1, Json(Database.ToSharedRef())) && Statement.Execute();
	}
	return Db.Close() && bSaved;
}

bool ASpaceshipHUD::Load()
{
	IFileManager::Get().MakeDirectory(*Storage, true);
	FSQLiteDatabase Db;
	if (!Db.Open(*FPaths::Combine(Storage, TEXT("Crew.sqlite3")))) return false;
	if (!Db.Execute(TEXT("CREATE TABLE IF NOT EXISTS crew_state(id INTEGER PRIMARY KEY CHECK(id=1), payload TEXT NOT NULL)")))
	{
		Db.Close();
		return false;
	}
	FString Payload;
	const int64 Rows = Db.Execute(TEXT("SELECT payload FROM crew_state WHERE id=1"), [&Payload](const FSQLitePreparedStatement& Row)
	{
		return Row.GetColumnValueByIndex(0, Payload) ? ESQLitePreparedStatementExecuteRowResult::Continue : ESQLitePreparedStatementExecuteRowResult::Error;
	});
	if (!Db.Close() || Rows < 0) return false;
	if (Rows == 0)
	{
		Database = MakeShared<FJsonObject>();
		Database->SetNumberField(TEXT("schema"), 1);
		Database->SetArrayField(TEXT("profiles"), { MakeShared<FJsonValueObject>(MakeProfile(TEXT("Child"), TEXT("2022-06-10"))),
			MakeShared<FJsonValueObject>(MakeProfile(TEXT("Adult"), TEXT("1998-06-10"))) });
		Database->SetArrayField(TEXT("runs"), {});
		return Save();
	}
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Payload), Database) || !Database) return false;
	if (Database->GetIntegerField(TEXT("schema")) != 1) return false;
	for (const auto& Entry : Database->GetArrayField(TEXT("runs")))
	{
		const auto Run = Entry->AsObject();
		if (Run->GetStringField(TEXT("outcome")) == TEXT("In progress"))
		{
			Run->SetStringField(TEXT("outcome"), TEXT("Interrupted"));
		}
	}
	return Save();
}

int32 ASpaceshipHUD::Age(const FJsonObject& Profile) const
{
	FDateTime Birth;
	if (!Birthday(Profile.GetStringField(TEXT("birthday")), Birth)) return 0;
	const FDateTime Today = FDateTime::Now();
	return Today.GetYear() - Birth.GetYear() -
		(Today.GetMonth() < Birth.GetMonth() || (Today.GetMonth() == Birth.GetMonth() && Today.GetDay() < Birth.GetDay()));
}

void ASpaceshipHUD::BeginPlay()
{
	Super::BeginPlay();
	Storage = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPlatformProcess::UserSettingsDir(), TEXT("SpaceshipGameCrew")));
	bStorageReady = Load();
	if (!bStorageReady) Status = TEXT("Unable to open crew database: ") + Storage;
	LoadCockpitControls();
	const bool bPhysicalRequested = FParse::Param(FCommandLine::Get(), TEXT("CockpitTV")) ||
		FParse::Param(FCommandLine::Get(), TEXT("PhysicalCockpit"));
	bPendingCockpit = GetWorld()->WorldType == EWorldType::Game && FSlateApplication::IsInitialized() && FApp::CanEverRender();
	FDisplayMetrics Metrics;
	if (bPendingCockpit) FDisplayMetrics::RebuildDisplayMetrics(Metrics);
	bDesktopCockpit = FParse::Param(FCommandLine::Get(), TEXT("DesktopCockpit")) ||
		(!bPhysicalRequested && Metrics.MonitorInfo.Num() < 3);
	if (!bPendingCockpit) ShowMenu();
}

void ASpaceshipHUD::ConfigureCockpitWindows()
{
	FDisplayMetrics Metrics;
	FDisplayMetrics::RebuildDisplayMetrics(Metrics);
	const FMonitorInfo* Primary = Metrics.MonitorInfo.FindByPredicate([](const FMonitorInfo& Monitor) { return Monitor.bIsPrimary; });
#if PLATFORM_MAC
	// NSScreen's first entry is the menu-bar display. mainScreen can follow focus.
	if (!Metrics.MonitorInfo.IsEmpty()) Primary = &Metrics.MonitorInfo[0];
#endif
	TArray<const FMonitorInfo*> External;
	for (const FMonitorInfo& Monitor : Metrics.MonitorInfo)
	{
		if (&Monitor != Primary) External.Add(&Monitor);
	}
	External.Sort([](const FMonitorInfo& A, const FMonitorInfo& B)
	{
		return A.DisplayRect.Left == B.DisplayRect.Left
			? A.DisplayRect.Top < B.DisplayRect.Top : A.DisplayRect.Left < B.DisplayRect.Left;
	});
	int32 DisplayNumber = External.Num() >= 2 ? 2 : 1;
	FParse::Value(FCommandLine::Get(), TEXT("CockpitDisplay="), DisplayNumber);
	for (int32 Index = 0; Index < External.Num(); ++Index)
	{
		UE_LOG(LogTemp, Display, TEXT("Cockpit display %d: %s at %d,%d"), Index + 1,
			*External[Index]->Name, External[Index]->WorkArea.Left, External[Index]->WorkArea.Top);
	}
	const auto ViewportWindow = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWindow() : nullptr;
	if (Primary && External.IsValidIndex(DisplayNumber - 1) && ViewportWindow)
	{
		const FMonitorInfo& TV = *External[DisplayNumber - 1];
		const FPlatformRect& Rect = TV.DisplayRect;
#if PLATFORM_MAC
		// Mac display metrics store width and height in Right and Bottom.
		const FVector2D Size(Rect.Right, Rect.Bottom);
#else
		const FVector2D Size(Rect.Right - Rect.Left, Rect.Bottom - Rect.Top);
#endif
		const FVector2D Position(Rect.Left, Rect.Top);
		ViewportWindow->SetWindowMode(EWindowMode::Windowed);
		ViewportWindow->ReshapeWindow(Position, Size);
		ViewportWindow->SetWindowMode(EWindowMode::WindowedFullscreen);
		const FPlatformRect& Main = Primary->WorkArea;
		ConsoleWindow = SNew(SWindow).Title(Txt(TEXT("Spaceship crew console")))
			.AutoCenter(EAutoCenter::None).ScreenPosition(FVector2D(Main.Left + 30, Main.Top + 30))
			.ClientSize(FVector2D(680, 700)).SupportsMaximize(false);
		UE_LOG(LogTemp, Display, TEXT("Cockpit flight window on display %d (%s): %.0fx%.0f at %.0f,%.0f"),
			DisplayNumber, *TV.Name, Size.X, Size.Y, Position.X, Position.Y);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("CockpitDisplay=%d is unavailable; using a single game window."), DisplayNumber);
	}
	int32 RadarDisplay = 1;
	FParse::Value(FCommandLine::Get(), TEXT("RadarDisplay="), RadarDisplay);
	if (External.IsValidIndex(RadarDisplay - 1) && RadarDisplay != DisplayNumber)
	{
		const auto& Rect = External[RadarDisplay - 1]->DisplayRect;
#if PLATFORM_MAC
		const FVector2D Size(Rect.Right, Rect.Bottom);
#else
		const FVector2D Size(Rect.Right - Rect.Left, Rect.Bottom - Rect.Top);
#endif
		RadarWindow = SNew(SWindow).Title(Txt(TEXT("Radar"))).AutoCenter(EAutoCenter::None)
			.ScreenPosition(FVector2D(Rect.Left, Rect.Top)).ClientSize(Size)
			.CreateTitleBar(false).UseOSWindowBorder(false).SizingRule(ESizingRule::FixedSize)
			.FocusWhenFirstShown(false).SupportsMaximize(false).SupportsMinimize(false)
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(FLinearColor(0.003f, 0.012f, 0.018f)).HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle(TEXT("Mono"), 14)).ColorAndOpacity(Ice)
					.Text_Lambda([this]
					{
						if (!IsFlying() && !(LaunchStations & 2)) return FText::GetEmpty();
						const auto* PC = GetOwningPlayerController();
						const auto* Ship = PC ? Cast<ASpacePilotPawn>(PC->GetPawn()) : nullptr;
						return Ship ? Txt(Ship->RadarText(RadarRangeKm())) : FText::GetEmpty();
					})
				]
			];
		FSlateApplication::Get().AddWindow(RadarWindow.ToSharedRef());
		RadarWindow->ReshapeWindow(FVector2D(Rect.Left, Rect.Top), Size);
	}

}

void ASpaceshipHUD::EndPlay(const EEndPlayReason::Type Reason)
{
	if (ActiveRun)
	{
		ActiveRun->SetStringField(TEXT("outcome"), TEXT("Exit"));
		ActiveRun->SetStringField(TEXT("ended"), Now());
		ActiveRun->SetNumberField(TEXT("seconds"), FPlatformTime::Seconds() - FlightStarted);
		ActiveRun->SetNumberField(TEXT("prompts"), Prompts);
		ActiveRun->SetNumberField(TEXT("answers"), Answers);
		Save();
		ActiveRun.Reset();
	}
	if (Overlay && GEngine && GEngine->GameViewport) GEngine->GameViewport->RemoveViewportWidgetContent(Overlay.ToSharedRef());
	if (ConsoleWindow) ConsoleWindow->RequestDestroyWindow();
	if (RadarWindow) RadarWindow->RequestDestroyWindow();
	if (FSlateApplication::IsInitialized() && DesktopInput)
		FSlateApplication::Get().UnregisterInputPreProcessor(DesktopInput);
	if (DashboardWindow) DashboardWindow->RequestDestroyWindow();
	Super::EndPlay(Reason);
}

void ASpaceshipHUD::Heading(const FString& Title, const FString& Detail)
{
	Menu->ClearChildren();
	Portraits.Reset();
	Menu->AddSlot().AutoHeight().Padding(0, 0, 0, 8)
		[SNew(STextBlock).Text(Txt(Title)).ColorAndOpacity(Ice).Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 32))];
	if (!Detail.IsEmpty()) Menu->AddSlot().AutoHeight().Padding(0, 0, 0, 12)
		[SNew(STextBlock).Text(Txt(Detail)).ColorAndOpacity(Muted).AutoWrapText(true)];
	if (!Status.IsEmpty()) Menu->AddSlot().AutoHeight().Padding(0, 0, 0, 10)
		[SNew(STextBlock).Text(Txt(Status)).ColorAndOpacity(FLinearColor(1.0f, 0.72f, 0.33f)).AutoWrapText(true)];
}

void ASpaceshipHUD::Button(const FString& Label, TFunction<void()> Action, bool bEnabled, bool bPrimary)
{
	Menu->AddSlot().AutoHeight().Padding(0, 4)
		[SNew(SButton).ButtonStyle(&ConsoleButton(bPrimary)).IsEnabled(bEnabled).ContentPadding(FMargin(16, bPrimary ? 15 : 10))
		 .OnClicked_Lambda([Action = MoveTemp(Action)] { Action(); return FReply::Handled(); })
		 [SNew(STextBlock).Text(Txt(Label)).ColorAndOpacity(bEnabled ? Ice : Muted)
		  .Font(FCoreStyle::GetDefaultFontStyle(bPrimary ? TEXT("Bold") : TEXT("Regular"), 15)).AutoWrapText(true)]];
}

void ASpaceshipHUD::ShowMenu()
{
	if (APlayerController* PC = GetOwningPlayerController())
	{
		PC->bShowMouseCursor = true;
		PC->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false));
	}
	if (!Menu)
	{
		ConsoleStars = LoadObject<UTexture2D>(nullptr, TEXT("/Game/SolarSystem/T_Stars.T_Stars"));
		const auto StarBrush = MakeShared<FSlateBrush>();
		StarBrush->SetResourceObject(ConsoleStars);
		StarBrush->ImageSize = FVector2D(560, 84);
		Overlay = SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[SNew(SBox).WidthOverride(580).MaxDesiredHeight(630)
			 [SNew(SBorder).BorderImage(&Shell).Padding(20)
			  [SNew(SVerticalBox)
			   + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 16)
			   [SNew(SBorder).BorderImage(&Header).Padding(0)
			    [SNew(SOverlay).Clipping(EWidgetClipping::ClipToBounds)
			     + SOverlay::Slot()
			     [SNew(SImage).Image_Lambda([StarBrush]() -> const FSlateBrush* { return &StarBrush.Get(); })
			      .Visibility(ConsoleStars ? EVisibility::HitTestInvisible : EVisibility::Collapsed)
			      .ColorAndOpacity(FLinearColor(0.27f, 0.55f, 0.74f, 0.28f))]
			     + SOverlay::Slot().Padding(16, 12)
			     [SNew(SVerticalBox)
			      + SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(Txt(TEXT("FLIGHT DECK")))
			       .Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 11)).ColorAndOpacity(Muted)]
			      + SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(Txt(TEXT("Spaceship Crew Console")))
			       .Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 21)).ColorAndOpacity(Ice)]]]]
			   + SVerticalBox::Slot().FillHeight(1)
			   [SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(Menu, SVerticalBox)]]]]];
		if (ConsoleWindow)
		{
			ConsoleWindow->SetContent(Overlay.ToSharedRef());
			FSlateApplication::Get().AddWindow(ConsoleWindow.ToSharedRef());
		}
		else if (GEngine && GEngine->GameViewport) GEngine->GameViewport->AddViewportWidgetContent(Overlay.ToSharedRef(), 10);
	}
	Overlay->SetVisibility(EVisibility::Visible);
	bMainTravel = bSelectingGame = false;
	LaunchPhase = ELaunchPhase::Idle;
	bSolarMission = bShowSolarMap = false;
	Crew.Reset();
	Difficulty.Reset();
	bParentUnlocked = false;
	ShowSelection();
}

void ASpaceshipHUD::CrewStatus(int32 CurrentSeat)
{
	const auto Seats = SNew(SHorizontalBox);
	for (int32 Seat = 0; Seat < 3; ++Seat)
	{
		const bool bAssigned = Crew.IsValidIndex(Seat);
		const FString Name = bAssigned ? Crew[Seat]->GetStringField(TEXT("name")) :
			(Seat == CurrentSeat ? TEXT("Choose player") : Seat == 0 ? TEXT("Required") : TEXT("Optional"));
		Seats->AddSlot().FillWidth(1).Padding(0, 0, Seat < 2 ? 6 : 0, 0)
			[SNew(SBorder).BorderImage(Seat == CurrentSeat ? &SelectedStation : &Station).Padding(8)
			 [SNew(SVerticalBox)
			  + SVerticalBox::Slot().AutoHeight()
			  [SNew(STextBlock).Text(Txt(Roles[Seat])).ColorAndOpacity(Ice).Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 12))]
			  + SVerticalBox::Slot().AutoHeight()
			  [SNew(STextBlock).Text(Txt(Name)).ColorAndOpacity(Muted).OverflowPolicy(ETextOverflowPolicy::Ellipsis)]]];
	}
	Menu->AddSlot().AutoHeight().Padding(0, 0, 0, 12)[Seats];
}

void ASpaceshipHUD::ShowSelection()
{
	const int32 Slot = Crew.Num();
	Heading(FString::Printf(TEXT("Choose the %s"), Roles[Slot]));
	CrewStatus(Slot);
	if (!bStorageReady) return;
	AddProfileGrid(false);
	if (Slot == 1)
	{
		Button(TEXT("Fly Solo"), [this] { ShowOptions(); });
		Button(TEXT("Quick Start · Solo"), [this] { StartFlight(); });
	}
	if (Slot == 2) Button(TEXT("Launch with Two"), [this] { ShowOptions(); });
	if (Slot > 0) Button(TEXT("Back"), [this] { Crew.Pop(); Difficulty.Pop(); ShowSelection(); });
	else Button(TEXT("Parent settings"), [this] { ShowParent(); });
}

void ASpaceshipHUD::AddProfileGrid(bool bManage)
{
	static const TArray<TSharedPtr<FString>> SortOptions = {
		MakeShared<FString>(TEXT("Name A–Z")), MakeShared<FString>(TEXT("Name Z–A")),
		MakeShared<FString>(TEXT("Youngest first")), MakeShared<FString>(TEXT("Oldest first")),
		MakeShared<FString>(TEXT("Recently added"))
	};
	Menu->AddSlot().AutoHeight().Padding(0, 0, 0, 8)
		[SNew(SHorizontalBox)
		 + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)
		 [SNew(STextBlock).Text(Txt(TEXT("Sort by"))).ColorAndOpacity(Muted)]
		 + SHorizontalBox::Slot().AutoWidth()
		 [SNew(SComboBox<TSharedPtr<FString>>).OptionsSource(&SortOptions)
		  .InitiallySelectedItem(SortOptions[ProfileSort])
		  .OnGenerateWidget_Lambda([](TSharedPtr<FString> Item) { return SNew(STextBlock).Text(Txt(*Item)); })
		  .OnSelectionChanged_Lambda([this, bManage](TSharedPtr<FString> Item, ESelectInfo::Type)
		  {
			  const int32 Index = SortOptions.IndexOfByKey(Item);
			  if (Index == INDEX_NONE || ProfileSort == Index) return;
			  ProfileSort = Index;
			  if (bManage) ShowParent(); else ShowSelection();
		  })
		  [SNew(STextBlock).Text_Lambda([this] { return Txt(*SortOptions[ProfileSort]); })]]];

	TArray<TSharedPtr<FJsonObject>> Profiles;
	for (const auto& Entry : Database->GetArrayField(TEXT("profiles")))
	{
		const auto Profile = Entry->AsObject();
		if (bManage || !Profile->GetBoolField(TEXT("archived"))) Profiles.Add(Profile);
	}
	Profiles.StableSort([this](const TSharedPtr<FJsonObject>& A, const TSharedPtr<FJsonObject>& B)
	{
		const FString AName = A->GetStringField(TEXT("name"));
		const FString BName = B->GetStringField(TEXT("name"));
		const int32 NameOrder = AName.Compare(BName, ESearchCase::IgnoreCase);
		if (ProfileSort == 1) return NameOrder > 0;
		if (ProfileSort == 2 || ProfileSort == 3)
		{
			const FString ABirth = A->GetStringField(TEXT("birthday"));
			const FString BBirth = B->GetStringField(TEXT("birthday"));
			if (ABirth != BBirth) return ProfileSort == 2 ? ABirth > BBirth : ABirth < BBirth;
		}
		else if (ProfileSort == 4)
		{
			FString ACreated, BCreated;
			A->TryGetStringField(TEXT("created"), ACreated);
			B->TryGetStringField(TEXT("created"), BCreated);
			if (ACreated != BCreated) return ACreated > BCreated;
		}
		return NameOrder < 0;
	});

	const auto Grid = SNew(SUniformGridPanel).SlotPadding(FMargin(4));
	constexpr int32 Columns = 3;
	for (int32 Index = 0; Index < Profiles.Num(); ++Index)
	{
		const auto Profile = Profiles[Index];
		const FString Name = Profile->GetStringField(TEXT("name"));
		const bool bTaken = !bManage && Crew.Contains(Profile);
		TSharedPtr<SWidget> Avatar;
		FString Picture;
		if (Profile->TryGetStringField(TEXT("picture"), Picture) && !Picture.IsEmpty())
		{
			if (UTexture2D* Texture = FImageUtils::ImportFileAsTexture2D(FPaths::Combine(Storage, Picture)))
			{
				Portraits.Add(Texture);
				const auto Brush = MakeShared<FSlateBrush>();
				Brush->SetResourceObject(Texture);
				Brush->ImageSize = FVector2D(Texture->GetSizeX(), Texture->GetSizeY());
				Avatar = SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
					[SNew(SImage).Image_Lambda([Brush]() -> const FSlateBrush* { return &Brush.Get(); })];
			}
		}
		if (!Avatar)
		{
			Avatar = SNew(SBorder).BorderImage(&Callsign).HAlign(HAlign_Center).VAlign(VAlign_Center)
				[SNew(STextBlock).Text(Txt(Name.Left(1).ToUpper())).ColorAndOpacity(Ice)
				 .Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 22))];
		}
		const FString Caption = bTaken ? TEXT("Assigned") : Profile->GetBoolField(TEXT("archived"))
			? TEXT("Archived") : FString::Printf(TEXT("Age %d"), Age(*Profile));
		Grid->AddSlot(Index % Columns, Index / Columns)
			[SNew(SButton).ButtonStyle(&ConsoleButton(false)).IsEnabled(!bTaken)
			 .ContentPadding(FMargin(8)).HAlign(HAlign_Center).ToolTipText(Txt(Name))
			 .OnClicked_Lambda([this, Profile, bManage]
			 {
				 if (bManage) ShowProfileEditor(Profile);
				 else
				 {
					 bSelectingGame = true;
					 Crew.Add(Profile);
					 Difficulty.Add(Profile->GetIntegerField(Roles[Crew.Num() - 1]));
					 if (Crew.Num() == 3) ShowOptions(); else ShowSelection();
				 }
				 return FReply::Handled();
			 })
			 [SNew(SBox).WidthOverride(144)
			  [SNew(SVerticalBox)
			   + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			   [SNew(SBox).WidthOverride(62).HeightOverride(62)[Avatar.ToSharedRef()]]
			   + SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0).HAlign(HAlign_Center)
			   [SNew(STextBlock).Text(Txt(Name)).ColorAndOpacity(bTaken ? Muted : Ice)
				.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 13)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)]
			   + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			   [SNew(STextBlock).Text(Txt(Caption)).ColorAndOpacity(Muted)]]]];
	}
	Menu->AddSlot().AutoHeight()[Grid];
}

void ASpaceshipHUD::ShowOptions()
{
	bSelectingGame = true;
	Heading(TEXT("Flight setup"), bMainTravel ? TEXT("Main Travel") : TEXT("Free Fly"));
	Button(bMainTravel ? TEXT("Mode · Main Travel  ›") : TEXT("Mode · Free Fly  ›"),
		[this] { bMainTravel = !bMainTravel; if (bMainTravel) bSolarMission = true; ShowOptions(); });
	CrewStatus(INDEX_NONE);
	Button(bSolarMission ? TEXT("Destination · Solar System  ›") : TEXT("Destination · Test  ›"),
		[this] { bSolarMission = !bSolarMission; ShowOptions(); });
	for (int32 Seat = 0; Seat < Crew.Num(); ++Seat)
	{
		Button(FString::Printf(TEXT("%s · %s · %s  ›"), Roles[Seat], *Crew[Seat]->GetStringField(TEXT("name")), Levels[Difficulty[Seat]]),
			[this, Seat] { Difficulty[Seat] = (Difficulty[Seat] + 1) % 3; ShowOptions(); }, !DifficultyLocked(*Crew[Seat], Seat));
	}
	Button(TEXT("Launch flight"), [this] { if (bMainTravel) BeginLaunch(); else StartFlight(); }, true, true);
	Button(TEXT("Change crew"), [this] { ShowMenu(); });
}

void ASpaceshipHUD::ShowParent()
{
	const bool bSetup = !Database->HasField(TEXT("pin"));
	Heading(TEXT("Parent settings"), bSetup ? TEXT("Create a PIN with 4–12 digits.") : FString());
	if (!bParentUnlocked)
	{
		const auto Field = SNew(SEditableTextBox).IsPassword(true).HintText(Txt(TEXT("Parent PIN")));
		Menu->AddSlot().AutoHeight()[Field];
		Button(bSetup ? TEXT("Set PIN") : TEXT("Unlock"), [this, Field, bSetup]
		{
			const FString Pin = Field->GetText().ToString();
			if (FPlatformTime::Seconds() < NextPinAttempt) return;
			NextPinAttempt = FPlatformTime::Seconds() + 2.0;
			if (bSetup && Pin.Len() >= 4 && Pin.Len() <= 12 && Pin.IsNumeric() && !Pin.Contains(TEXT(".")) && !Pin.Contains(TEXT("+")) && !Pin.Contains(TEXT("-")))
			{
				const FString Salt = NewId();
				Database->SetStringField(TEXT("salt"), Salt);
				Database->SetStringField(TEXT("pin"), PinHash(Salt, Pin));
				bParentUnlocked = Save();
				if (!bParentUnlocked) { Database->RemoveField(TEXT("salt")); Database->RemoveField(TEXT("pin")); }
			}
			else if (!bSetup) bParentUnlocked = PinHash(Database->GetStringField(TEXT("salt")), Pin) == Database->GetStringField(TEXT("pin"));
			Status = bParentUnlocked ? FString() : TEXT("PIN could not be accepted. Wait two seconds and try again.");
			ShowParent();
		});
	}
	else
	{
		Button(TEXT("Add profile"), [this] { ShowProfileEditor(nullptr); });
		AddProfileGrid(true);
		Button(TEXT("Export history to Excel"), [this] { ExportHistory(); ShowParent(); });
	}
	Button(TEXT("Back to crew selection"), [this] { Status.Reset(); ShowMenu(); });
}

void ASpaceshipHUD::ShowProfileEditor(TSharedPtr<FJsonObject> Profile)
{
	const bool bNew = !Profile;
	if (bNew) Profile = MakeProfile(TEXT(""), TEXT(""));
	Heading(bNew ? TEXT("Add profile") : TEXT("Edit profile"), TEXT("Enter a birthday and optionally a PNG or JPEG filename from Profile Pictures, or paste its full path."));
	const auto Name = SNew(SEditableTextBox).Text(Txt(Profile->GetStringField(TEXT("name")))).HintText(Txt(TEXT("Name")));
	const auto Birth = SNew(SEditableTextBox).Text(Txt(Profile->GetStringField(TEXT("birthday")))).HintText(Txt(TEXT("Birthday · YYYY-MM-DD")));
	const auto Picture = SNew(SEditableTextBox).HintText(Txt(TEXT("Portrait filename or path")));
	Menu->AddSlot().AutoHeight().Padding(0, 4)[Name];
	Menu->AddSlot().AutoHeight().Padding(0, 4)[Birth];
	Menu->AddSlot().AutoHeight().Padding(0, 4)[Picture];
	const auto Defaults = MakeShared<TArray<int32>>();
	const auto Locks = MakeShared<TArray<bool>>();
	for (int32 Seat = 0; Seat < 3; ++Seat)
	{
		Defaults->Add(Profile->GetIntegerField(Roles[Seat]));
		Locks->Add(DifficultyLocked(*Profile, Seat));
		Menu->AddSlot().AutoHeight().Padding(0, 4)[SNew(SButton)
			.OnClicked_Lambda([Defaults, Seat] { (*Defaults)[Seat] = ((*Defaults)[Seat] + 1) % 3; return FReply::Handled(); })
			[SNew(STextBlock).Text_Lambda([Defaults, Seat] { return Txt(FString(Roles[Seat]) + TEXT(" default · ") + Levels[(*Defaults)[Seat]]); })]];
		Menu->AddSlot().AutoHeight().Padding(0, 4)[SNew(SButton)
			.OnClicked_Lambda([Locks, Seat] { (*Locks)[Seat] = !(*Locks)[Seat]; return FReply::Handled(); })
			[SNew(STextBlock).Text_Lambda([Locks, Seat]
			{
				return Txt(FString(Roles[Seat]) + ((*Locks)[Seat] ? TEXT(" · Locked to default") : TEXT(" · Easier to Harder allowed")));
			})]];
	}
	const auto Error = SNew(STextBlock).AutoWrapText(true);
	Menu->AddSlot().AutoHeight()[Error];
	Button(TEXT("Save profile"), [this, Profile, bNew, Name, Birth, Picture, Defaults, Locks, Error]
	{
		FDateTime Date;
		const FString Display = Name->GetText().ToString().TrimStartAndEnd();
		const FString DateText = Birth->GetText().ToString().TrimStartAndEnd();
		if (Display.IsEmpty() || Display.Len() > 48 || !Birthday(DateText, Date))
		{
			Error->SetText(Txt(TEXT("Enter a name up to 48 characters and a valid birthday in YYYY-MM-DD format.")));
			return;
		}
		const auto Previous = Profile->Values;
		FString Source = Picture->GetText().ToString().TrimStartAndEnd();
		if (Source.Len() >= 2 && ((Source.StartsWith(TEXT("'")) && Source.EndsWith(TEXT("'"))) ||
			(Source.StartsWith(TEXT("\"")) && Source.EndsWith(TEXT("\"")))))
		{
			Source = Source.Mid(1, Source.Len() - 2);
		}
		if (!Source.IsEmpty())
		{
			const FString PortraitDirectory = FPaths::Combine(Storage, TEXT("Profile Pictures"));
			if (FPaths::GetCleanFilename(Source) == Source)
				Source = FPaths::Combine(PortraitDirectory, Source);
			FPaths::NormalizeFilename(Source);
			FPaths::CollapseRelativeDirectories(Source);
			const int64 Bytes = IFileManager::Get().FileSize(*Source);
			if (Bytes <= 0 || Bytes > 8 * 1024 * 1024 || !FImageUtils::ImportFileAsTexture2D(Source))
			{
				Error->SetText(Txt(TEXT("Could not read the portrait. Use a PNG or JPEG under 8 MB from Profile Pictures.")));
				return;
			}
			FString File = Source;
			if (FPaths::IsUnderDirectory(Source, PortraitDirectory))
			{
				FPaths::MakePathRelativeTo(File, *(Storage + TEXT("/")));
			}
			else
			{
				File = NewId() + TEXT(".") + FPaths::GetExtension(Source);
				if (IFileManager::Get().Copy(*FPaths::Combine(Storage, File), *Source) != COPY_OK)
				{
					Error->SetText(Txt(TEXT("Could not copy the portrait. Try moving it into Profile Pictures.")));
					return;
				}
			}
			Profile->SetStringField(TEXT("picture"), File);
		}
		Profile->SetStringField(TEXT("name"), Display);
		Profile->SetStringField(TEXT("birthday"), DateText);
		for (int32 Seat = 0; Seat < 3; ++Seat)
		{
			Profile->SetNumberField(Roles[Seat], (*Defaults)[Seat]);
			Profile->SetBoolField(FString(Roles[Seat]) + TEXT("Locked"), (*Locks)[Seat]);
		}
		auto Profiles = Database->GetArrayField(TEXT("profiles"));
		if (bNew) { Profiles.Add(MakeShared<FJsonValueObject>(Profile.ToSharedRef())); Database->SetArrayField(TEXT("profiles"), Profiles); }
		if (!Save())
		{
			Profile->Values = Previous;
			if (bNew) { Profiles.Pop(); Database->SetArrayField(TEXT("profiles"), Profiles); }
			Error->SetText(Txt(TEXT("Could not save the profile database.")));
			return;
		}
		Status.Reset();
		ShowParent();
	});
	if (!bNew) Button(TEXT("View role history"), [this, Profile] { ShowProfileHistory(Profile); });
	if (!bNew) Button(Profile->GetBoolField(TEXT("archived")) ? TEXT("Restore profile") : TEXT("Archive profile"), [this, Profile]
	{
		const bool bWasArchived = Profile->GetBoolField(TEXT("archived"));
		Profile->SetBoolField(TEXT("archived"), !bWasArchived);
		if (!Save()) { Profile->SetBoolField(TEXT("archived"), bWasArchived); Status = TEXT("Could not save the profile database."); }
		ShowParent();
	});
	Button(TEXT("Back"), [this] { ShowParent(); });
}

void ASpaceshipHUD::ShowProfileHistory(TSharedPtr<FJsonObject> Profile)
{
	Heading(Profile->GetStringField(TEXT("name")), TEXT("Flight history by role"));
	const FString Id = Profile->GetStringField(TEXT("id"));
	const auto& Runs = Database->GetArrayField(TEXT("runs"));
	for (const TCHAR* Role : Roles)
	{
		int32 Count = 0;
		TArray<FString> Recent;
		for (int32 Index = Runs.Num() - 1; Index >= 0; --Index)
		{
			const auto Run = Runs[Index]->AsObject();
			for (const auto& Entry : Run->GetArrayField(TEXT("seats")))
			{
				const auto Seat = Entry->AsObject();
				if (Seat->GetStringField(TEXT("profile")) == Id && Seat->GetStringField(TEXT("role")) == Role)
				{
					++Count;
					if (Recent.Num() < 5)
					{
						Recent.Add(Run->GetStringField(TEXT("started")).Left(10) + TEXT("   ") +
							Run->GetStringField(TEXT("mission")) + TEXT("   ") + Run->GetStringField(TEXT("outcome")));
					}
				}
			}
		}
		Menu->AddSlot().AutoHeight().Padding(0, 8)[SNew(STextBlock).Text(Txt(FString::Printf(TEXT("%s · %d flights"), Role, Count)))];
		for (const FString& Line : Recent) Menu->AddSlot().AutoHeight()[SNew(STextBlock).Text(Txt(Line))];
	}
	Button(TEXT("Back"), [this, Profile] { ShowProfileEditor(Profile); });
}

void ASpaceshipHUD::StartFlight()
{
	if (Crew.IsEmpty() || ActiveRun) return;
	ActiveRun = MakeShared<FJsonObject>();
	ActiveRun->SetStringField(TEXT("id"), NewId());
	ActiveRun->SetStringField(TEXT("started"), Now());
	FString Version;
	GConfig->GetString(TEXT("/Script/EngineSettings.GeneralProjectSettings"), TEXT("ProjectVersion"), Version, GGameIni);
	ActiveRun->SetStringField(TEXT("version"), Version);
	ActiveRun->SetStringField(TEXT("mode"), bMainTravel ? TEXT("Main Travel") : TEXT("Free Fly"));
	ActiveRun->SetStringField(TEXT("mission"), bSolarMission ? TEXT("Solar System") : TEXT("Test"));
	ActiveRun->SetStringField(TEXT("map"), GetWorld()->GetMapName());
	ActiveRun->SetStringField(TEXT("outcome"), TEXT("In progress"));
	TArray<TSharedPtr<FJsonValue>> Seats;
	for (int32 Index = 0; Index < Crew.Num(); ++Index)
	{
		const auto Seat = MakeShared<FJsonObject>();
		const int32 Years = Age(*Crew[Index]);
		Seat->SetStringField(TEXT("role"), Roles[Index]);
		Seat->SetStringField(TEXT("profile"), Crew[Index]->GetStringField(TEXT("id")));
		Seat->SetStringField(TEXT("name"), Crew[Index]->GetStringField(TEXT("name")));
		Seat->SetNumberField(TEXT("age"), Years);
		Seat->SetStringField(TEXT("difficulty"), Levels[Difficulty[Index]]);
		if (Index == 0)
		{
			const float Rate = FMath::Clamp((Years <= 5 ? 0.60f : Years <= 10 ? 0.80f : 1.0f) + (Difficulty[Index] - 1) * 0.12f, 0.35f, 1.2f);
			Seat->SetNumberField(TEXT("turn_rate_multiplier"), Rate);
			Seat->SetNumberField(TEXT("stability_assist"), Years <= 5 ? 3.0f : 1.8f);
		}
		else if (Index == 1)
		{
			Seat->SetNumberField(TEXT("prompt_interval_multiplier"), 1.0f + (1 - Difficulty[Index]) * 0.25f);
			Seat->SetNumberField(TEXT("prompt_timeout_seconds"), Years <= 3 ? 0.0f : Years <= 6 ? 10.0f + (1 - Difficulty[Index]) * 2.0f : 6.0f + (1 - Difficulty[Index]) * 2.0f);
		}
		Seats.Add(MakeShared<FJsonValueObject>(Seat));
	}
	ActiveRun->SetArrayField(TEXT("seats"), Seats);
	auto Runs = Database->GetArrayField(TEXT("runs"));
	Runs.Add(MakeShared<FJsonValueObject>(ActiveRun.ToSharedRef()));
	Database->SetArrayField(TEXT("runs"), Runs);
	if (!Save())
	{
		Runs.Pop();
		Database->SetArrayField(TEXT("runs"), Runs);
		ActiveRun.Reset();
		Status = TEXT("Could not record the flight. Check the crew database folder.");
		ShowOptions();
		return;
	}
	FlightStarted = FPlatformTime::Seconds();
	NextPrompt = FlightStarted + FMath::FRandRange(3.0f, 7.0f);
	Prompts = Answers = 0;
	bParentUnlocked = bLampOn = false;
	Door = 0.0f;
	if (APlayerController* PC = GetOwningPlayerController())
	{
		if (auto* Ship = Cast<ASpacePilotPawn>(PC->GetPawn()))
		{
			const auto Pilot = Seats[0]->AsObject();
			Ship->PrepareCrewFlight(Pilot->GetNumberField(TEXT("turn_rate_multiplier")), Pilot->GetNumberField(TEXT("stability_assist")), bSolarMission);
		}
		PC->bShowMouseCursor = false;
		PC->SetInputMode(FInputModeGameOnly());
	}
	if (ConsoleWindow)
	{
		Heading(TEXT("Flight in progress"), TEXT("The cockpit view is on the TV."));
		Button(TEXT("End flight"), [this] { FinishFlight(); });
		if (const auto ViewportWindow = GEngine->GameViewport->GetWindow()) ViewportWindow->BringToFront(true);
	}
	else Overlay->SetVisibility(EVisibility::Collapsed);
}

void ASpaceshipHUD::FinishFlight()
{
	if (!ActiveRun) return;
	ActiveRun->SetStringField(TEXT("outcome"), TEXT("Finished"));
	ActiveRun->SetStringField(TEXT("ended"), Now());
	ActiveRun->SetNumberField(TEXT("seconds"), FPlatformTime::Seconds() - FlightStarted);
	ActiveRun->SetNumberField(TEXT("prompts"), Prompts);
	ActiveRun->SetNumberField(TEXT("answers"), Answers);
	if (!Save()) { Status = TEXT("Could not save flight results. Try ending the flight again."); return; }
	const double Seconds = ActiveRun->GetNumberField(TEXT("seconds"));
	ActiveRun.Reset();
	LaunchStations = 0;
	TravelIssue.Reset();
	LaunchPhase = ELaunchPhase::Idle;
	bSelectingGame = false;
	bLampOn = false;
	Door = 0.0f;
	if (auto* PC = GetOwningPlayerController())
	{
		if (auto* Ship = Cast<ASpacePilotPawn>(PC->GetPawn())) Ship->StopSolarFlight();
		PC->bShowMouseCursor = true;
		PC->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false));
	}
	Overlay->SetVisibility(EVisibility::Visible);
	Heading(TEXT("Flight complete"), FString::Printf(TEXT("Flight time: %.0f seconds   ·   Co-Pilot prompts answered: %d"), Seconds, Answers));
	Button(TEXT("Fly again"), [this] { if (bMainTravel) BeginLaunch(); else StartFlight(); });
	Button(TEXT("Return to hangar"), [this] { ShowMenu(); });
}

void ASpaceshipHUD::PressCoPilotButton()
{
	if (bMainTravel)
	{
		if (!TravelIssue || !IsFlying()) return;
		++Answers;
		const auto Success = TravelIssue->GetObjectField(TEXT("resolution"))->GetObjectField(TEXT("success"));
		TravelStatus = Success->GetStringField(TEXT("message"));
		const double Time = FPlatformTime::Seconds();
		TravelMessageUntil = Time + Success->GetNumberField(TEXT("message_seconds"));
		TravelCooldownUntil = Time + TravelIssue->GetObjectField(TEXT("activation"))->GetNumberField(TEXT("cooldown_seconds"));
		TravelIssue.Reset();
		return;
	}
	if (ActiveRun && Crew.Num() >= 2 && bLampOn)
	{
		++Answers;
		bLampOn = false;
		const double Multiplier = ActiveRun->GetArrayField(TEXT("seats"))[1]->AsObject()->GetNumberField(TEXT("prompt_interval_multiplier"));
		NextPrompt = FPlatformTime::Seconds() + FMath::FRandRange(3.0f, 8.0f) * Multiplier;
	}
}

void ASpaceshipHUD::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bPendingCockpit)
	{
		const bool bReady = GEngine && GEngine->GameViewport && GEngine->GameViewport->GetWindow();
		if (!bReady && GetWorld()->GetRealTimeSeconds() < 2.0) return;
		bPendingCockpit = false;
		if (bDesktopCockpit) ConfigureDesktopCockpit();
		else ConfigureCockpitWindows();
		ShowMenu();
	}

	if (bDesktopCockpit)
	{
		const double Time = FPlatformTime::Seconds();
		if (Time >= NextVirtualFrame)
		{
			NextVirtualFrame = Time + 0.25;
			LampFrame = MakeShared<FJsonObject>();
			WriteDashboard(*LampFrame);
			WriteLampOutputs(*LampFrame);
		}
	}

	if (LaunchPhase == ELaunchPhase::Boot && FPlatformTime::Seconds() - LaunchPhaseStarted >= 2.0)
	{
		LaunchPhase = ELaunchPhase::Ready;
		LaunchPhaseStarted = FPlatformTime::Seconds();
		Heading(TEXT("Launch"), TEXT("Press the big red button."));
		Button(TEXT("Launch · keyboard or mouse fallback"), [this] { CockpitLaunch(); }, true, true);
	}
	if (!ActiveRun) return;
	if (const APlayerController* PC = GetOwningPlayerController(); bSolarMission && PC && PC->WasInputKeyJustPressed(EKeys::M))
	{
		bShowSolarMap = !bShowSolarMap;
	}
	if (const APlayerController* PC = GetOwningPlayerController(); PC && PC->WasInputKeyJustPressed(EKeys::Escape))
	{
		FinishFlight();
		return;
	}
	const bool bWasFlying = IsFlying();
	Door = FMath::Min(1.0f, Door + DeltaSeconds * 0.7f);
	if (bMainTravel)
	{
		if (IsFlying() && !bWasFlying)
		{
			double GraceSeconds = 15;
			if (TravelCatalog) TravelCatalog->GetObjectField(TEXT("game_modes"))->GetObjectField(TEXT("main_travel"))
				->GetObjectField(TEXT("scheduler"))->TryGetNumberField(TEXT("grace_seconds_from_flight_enabled"), GraceSeconds);
			NextPrompt = FPlatformTime::Seconds() + GraceSeconds;
			LaunchPhase = ELaunchPhase::Idle;
		}
		if (IsFlying()) TickTravel(FPlatformTime::Seconds());
		return;
	}
	if (Crew.Num() < 2) return;
	const double Time = FPlatformTime::Seconds();
	if (!bLampOn && Time >= NextPrompt)
	{
		bLampOn = true;
		++Prompts;
		const double Timeout = ActiveRun->GetArrayField(TEXT("seats"))[1]->AsObject()->GetNumberField(TEXT("prompt_timeout_seconds"));
		PromptDeadline = Timeout > 0 ? Time + Timeout : 0;
	}
	else if (bLampOn && PromptDeadline > 0 && Time >= PromptDeadline)
	{
		bLampOn = false;
		NextPrompt = Time + FMath::FRandRange(3.0f, 8.0f);
	}
}

void ASpaceshipHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas) return;
	if (ActiveRun && Door >= 1.0f)
	{
		if (const auto* PC = GetOwningPlayerController())
		{
			if (auto* Ship = Cast<ASpacePilotPawn>(PC->GetPawn()); Ship && Ship->HasSolarFlight())
			{
				Ship->DrawSolarInstruments(*this, *Canvas, bShowSolarMap);
			}
		}
		return;
	}
	const float Width = Canvas->SizeX, Height = Canvas->SizeY;
	const float Opening = FMath::SmoothStep(0.0f, 1.0f, Door);
	const float Half = Width * 0.5f, Shift = Half * Opening;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const float X = Side == 0 ? -Shift : Half + Shift;
		DrawRect(FLinearColor(0.028f, 0.045f, 0.075f), X, 0, Half, Height);
		for (int32 Row = 0; Row < 6; ++Row)
		{
			DrawRect(FLinearColor(0.09f, 0.15f, 0.20f), X, Row * Height / 6 + 4, Half, 3);
		}
		DrawRect(FLinearColor(0.12f, 0.46f, 0.64f), X + (Side == 0 ? Half - 8 : 0), Height * 0.18f, 5, Height * 0.64f);
	}
}

void ASpaceshipHUD::ExportHistory()
{
	FCrewWorkbook::FSheet Runs{{TEXT("Run ID"), TEXT("Started (UTC)"), TEXT("Ended (UTC)"), TEXT("Seconds"),
		TEXT("Game version"), TEXT("Mode"), TEXT("Mission"), TEXT("Map"), TEXT("Outcome"), TEXT("Crew score"),
		TEXT("Pilot"), TEXT("Co-Pilot"), TEXT("Engineer"), TEXT("Prompts shown"), TEXT("Prompts answered")}};
	FCrewWorkbook::FSheet Seats{{TEXT("Run ID"), TEXT("Profile ID"), TEXT("Name at launch"), TEXT("Role"),
		TEXT("Age at launch"), TEXT("Difficulty"), TEXT("Settings at launch"), TEXT("Score"), TEXT("Prompts answered")}};
	FCrewWorkbook::FSheet Profiles{{TEXT("Profile ID"), TEXT("Name"), TEXT("Birthday"), TEXT("Status"),
		TEXT("Created (UTC)"), TEXT("Last played (UTC)"), TEXT("Pilot runs"), TEXT("Co-Pilot runs"), TEXT("Engineer runs"),
		TEXT("Personal best"), TEXT("Best mission"), TEXT("Best role")}};
	struct FHistory
	{
		FString LastPlayed;
		int32 Counts[3]{};
	};
	TMap<FString, FHistory> History;
	auto Field = [](const FJsonObject& Object, const TCHAR* Key)
	{
		FString Value;
		Object.TryGetStringField(Key, Value);
		return Value;
	};
	auto Number = [](const FJsonObject& Object, const TCHAR* Key)
	{
		double Value;
		return Object.TryGetNumberField(Key, Value) ? FString::SanitizeFloat(Value, 0) : FString();
	};
	for (const auto& Entry : Database->GetArrayField(TEXT("runs")))
	{
		const auto Run = Entry->AsObject();
		const FString Id = Field(*Run, TEXT("id")), Started = Field(*Run, TEXT("started"));
		FCrewWorkbook::FRow Row{Id, Started, Field(*Run, TEXT("ended")), Number(*Run, TEXT("seconds")),
			Field(*Run, TEXT("version")), Field(*Run, TEXT("mode")), Field(*Run, TEXT("mission")), Field(*Run, TEXT("map")),
			Field(*Run, TEXT("outcome")), Number(*Run, TEXT("score")), {}, {}, {}, Number(*Run, TEXT("prompts")), Number(*Run, TEXT("answers"))};
		const auto& CrewSeats = Run->GetArrayField(TEXT("seats"));
		for (int32 Index = 0; Index < CrewSeats.Num() && Index < 3; ++Index)
		{
			const auto Seat = CrewSeats[Index]->AsObject();
			const FString ProfileId = Field(*Seat, TEXT("profile")), Name = Field(*Seat, TEXT("name"));
			Row[10 + Index] = Name;
			auto& Player = History.FindOrAdd(ProfileId);
			++Player.Counts[Index];
			if (Started > Player.LastPlayed) Player.LastPlayed = Started;
			Seats.Add({Id, ProfileId, Name, Field(*Seat, TEXT("role")), Number(*Seat, TEXT("age")),
				Field(*Seat, TEXT("difficulty")), Json(Seat.ToSharedRef()), Number(*Seat, TEXT("score")),
				Index == 1 ? Number(*Run, TEXT("answers")) : FString()});
		}
		Runs.Add(MoveTemp(Row));
	}
	for (const auto& Entry : Database->GetArrayField(TEXT("profiles")))
	{
		const auto Profile = Entry->AsObject();
		const FString Id = Field(*Profile, TEXT("id"));
		const auto Player = History.FindRef(Id);
		Profiles.Add({Id, Field(*Profile, TEXT("name")), Field(*Profile, TEXT("birthday")),
			Profile->GetBoolField(TEXT("archived")) ? TEXT("Archived") : TEXT("Active"), Field(*Profile, TEXT("created")),
			Player.LastPlayed, FString::FromInt(Player.Counts[0]), FString::FromInt(Player.Counts[1]), FString::FromInt(Player.Counts[2]), {}, {}, {}});
	}
	const FString Folder = FPaths::Combine(Storage, TEXT("Exports"));
	IFileManager::Get().MakeDirectory(*Folder, true);
	const FString Path = FPaths::Combine(Folder, TEXT("SpaceshipHistory-") + FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S")) + TEXT(".xlsx"));
	Status = FCrewWorkbook::Save(Path, Runs, Seats, Profiles) ? TEXT("Exported: ") + Path : TEXT("Excel export failed: ") + Path;
}
