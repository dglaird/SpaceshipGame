#include "Async/Async.h"
#include "Containers/Queue.h"
#include "SpacePilotPawn.h"

#include "GameFramework/PlayerController.h"
#include "SpaceshipHUD.h"

#if PLATFORM_MAC || PLATFORM_WINDOWS
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Serialization/JsonSerializer.h"

#if PLATFORM_MAC
#include <fcntl.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#else
#include "Windows/WindowsHWrapper.h"
#endif

namespace
{
	int64 OpenPanelPort(const FString& Path)
	{
#if PLATFORM_MAC
		const int Descriptor = open(TCHAR_TO_UTF8(*Path), O_RDWR | O_NOCTTY | O_NONBLOCK);
		if (Descriptor < 0)
		{
			return -1;
		}
		termios Settings{};
		if (ioctl(Descriptor, TIOCEXCL) == 0 && tcgetattr(Descriptor, &Settings) == 0)
		{
			cfmakeraw(&Settings);
			Settings.c_cflag |= CLOCAL | CREAD;
			if (cfsetspeed(&Settings, B115200) == 0 && tcsetattr(Descriptor, TCSANOW, &Settings) == 0)
			{
				return Descriptor;
			}
		}
		close(Descriptor);
		return -1;
#else
		HANDLE Port = ::CreateFileW(*Path, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
		if (Port == INVALID_HANDLE_VALUE) return -1;
		DCB Settings{};
		Settings.DCBlength = sizeof(Settings);
		COMMTIMEOUTS Timeouts{};
		Timeouts.ReadIntervalTimeout = MAXDWORD;
		Timeouts.WriteTotalTimeoutConstant = 5;
		if (::GetCommState(Port, &Settings))
		{
			Settings.BaudRate = CBR_115200;
			Settings.ByteSize = 8;
			Settings.Parity = NOPARITY;
			Settings.StopBits = ONESTOPBIT;
			Settings.fBinary = true;
			Settings.fParity = Settings.fOutxCtsFlow = Settings.fOutxDsrFlow = false;
			Settings.fOutX = Settings.fInX = Settings.fDsrSensitivity = false;
			Settings.fDtrControl = DTR_CONTROL_ENABLE;
			Settings.fRtsControl = RTS_CONTROL_ENABLE;
			if (::SetCommState(Port, &Settings) && ::SetCommTimeouts(Port, &Timeouts))
			{
				return reinterpret_cast<int64>(Port);
			}
		}
		::CloseHandle(Port);
		return -1;
#endif
	}

	void ClosePanelPort(int64 Port)
	{
#if PLATFORM_MAC
		close(static_cast<int>(Port));
#else
		::CloseHandle(reinterpret_cast<HANDLE>(Port));
#endif
	}

	int32 ReadPanelPort(int64 Port, uint8* Data, int32 Size)
	{
#if PLATFORM_MAC
		return static_cast<int32>(read(static_cast<int>(Port), Data, Size));
#else
		DWORD Count = 0;
		return ::ReadFile(reinterpret_cast<HANDLE>(Port), Data, Size, &Count, nullptr) ? static_cast<int32>(Count) : -1;
#endif
	}

	int32 WritePanelPort(int64 Port, const char* Data, int32 Size)
	{
#if PLATFORM_MAC
		return static_cast<int32>(write(static_cast<int>(Port), Data, Size));
#else
		DWORD Count = 0;
		::WriteFile(reinterpret_cast<HANDLE>(Port), Data, Size, &Count, nullptr);
		return static_cast<int32>(Count);
#endif
	}

	TArray<FString> FindPanelPorts()
	{
		TArray<FString> Ports;
#if PLATFORM_MAC
		TArray<FString> Devices;
		IFileManager::Get().FindFiles(Devices, TEXT("/dev/cu.*"), true, false);
		for (const FString& Name : Devices)
		{
			if (Name.StartsWith(TEXT("cu.usb")) || Name.StartsWith(TEXT("cu.SLAB_USB")) ||
				Name.StartsWith(TEXT("cu.wchusb")))
			{
				Ports.Add(TEXT("/dev/") + Name);
			}
		}
#else
		TArray<WCHAR> Names;
		Names.SetNumUninitialized(32768);
		if (::QueryDosDeviceW(nullptr, Names.GetData(), Names.Num()))
		{
			for (const WCHAR* Name = Names.GetData(); *Name; Name += FCStringWide::Strlen(Name) + 1)
			{
				const FString Device(Name);
				if (Device.StartsWith(TEXT("COM")) && Device.Len() > 3 && Device.Mid(3).IsNumeric())
				{
					Ports.Add(TEXT("\\\\.\\") + Device);
				}
			}
		}
#endif
		return Ports;
	}

	void SendPanelMessage(int64 Descriptor, const TSharedRef<FJsonObject>& Message)
	{
		FString Line;
		const auto Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Line);
		FJsonSerializer::Serialize(Message, Writer);
		Line += TEXT("\n");
		const FTCHARToUTF8 Bytes(*Line);
		const int32 Written = WritePanelPort(Descriptor, Bytes.Get(), Bytes.Length());
		if (Written >= 0 && Written < Bytes.Length())
		{
			// End a truncated frame so the next update can be decoded independently.
			const char Newline = '\n';
			WritePanelPort(Descriptor, &Newline, 1);
		}
	}
}
#endif

#if PLATFORM_MAC || PLATFORM_WINDOWS
struct ASpacePilotPawn::FPanelIO
{
	struct FPanelPort
	{
		FString Path;
		TArray<uint8> Incoming;
		int64 Descriptor = -1;
		int32 Role = 0;
		double LastReply = 0.0;
		bool bDropLine = false;
		TMap<FString, bool> LastInputs;
		TMap<FString, uint32> LastPresses;
		int32 LastPanel1Lights = -1;
	};
	TArray<FPanelPort> PanelPorts;
	TSet<FString> UnidentifiedPorts;
	TQueue<TPair<FString, FString>, EQueueMode::Spsc> Events;
	TAtomic<bool> Busy{false};

	~FPanelIO()
	{
		for (const FPanelPort& Port : PanelPorts) ClosePanelPort(Port.Descriptor);
	}

	void Poll(const TSharedRef<FJsonObject>& Oled, const TSharedRef<FJsonObject>& Systems, const TSharedRef<FJsonObject>& Dashboard)
	{
		const double Now = FPlatformTime::Seconds();
		const auto Hello = MakeShared<FJsonObject>();
		Hello->SetNumberField(TEXT("v"), 1);
		Hello->SetStringField(TEXT("type"), TEXT("hello"));
		const auto Queue = [this](const FString& Action, const FString& Page)
		{
			Events.Enqueue(TPair<FString, FString>(Action, Page));
		};
		PanelPorts.RemoveAll([this, Now](const FPanelPort& Port)
		{
			if (Now - Port.LastReply <= (Port.Role ? 4.0 : 8.0))
			{
				return false;
			}
			if (Port.Role == 0 && !UnidentifiedPorts.Contains(Port.Path))
			{
				UnidentifiedPorts.Add(Port.Path);
				UE_LOG(LogTemp, Warning, TEXT("Cockpit USB port %s opened but did not report a board identity. Check that the board is running its flight sketch."), *Port.Path);
			}
			ClosePanelPort(Port.Descriptor);
			return true;
		});

		for (const FString& Path : FindPanelPorts())
		{
			if (!PanelPorts.ContainsByPredicate([&Path](const FPanelPort& Port) { return Port.Path == Path; }))
			{
				const int64 Descriptor = OpenPanelPort(Path);
				if (Descriptor >= 0)
				{
					FPanelPort& Port = PanelPorts.AddDefaulted_GetRef();
					Port.Descriptor = Descriptor;
					Port.Path = Path;
					Port.LastReply = Now;
				}
			}
		}

		for (FPanelPort& Port : PanelPorts)
		{
			uint8 Buffer[2048];
			const int32 Count = ReadPanelPort(Port.Descriptor, Buffer, sizeof(Buffer));
			for (int32 Index = 0; Index < Count; ++Index)
			{
				const uint8 Byte = Buffer[Index];
				if (Byte != '\n')
				{
					if (Port.Incoming.Num() >= 2048)
					{
						Port.bDropLine = true;
					}
					if (!Port.bDropLine)
					{
						Port.Incoming.Add(Byte);
					}
					continue;
				}
				TSharedPtr<FJsonObject> Input;
				if (!Port.bDropLine && Port.Incoming.Num())
				{
					Port.Incoming.Add(0);
					FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(UTF8_TO_TCHAR(Port.Incoming.GetData())), Input);
				}
				Port.Incoming.Reset();
				Port.bDropLine = false;
				int32 Version = 0;
				FString Type, Board, Id, Event;
				if (!Input || !Input->TryGetNumberField(TEXT("v"), Version) || Version != 1 ||
					!Input->TryGetStringField(TEXT("type"), Type))
				{
					continue;
				}
				Input->TryGetStringField(TEXT("board"), Board);
				Input->TryGetStringField(TEXT("id"), Id);
				Input->TryGetStringField(TEXT("event"), Event);
				if (Type == TEXT("hello"))
				{
					const int32 PreviousRole = Port.Role;
					Port.Role = Board == TEXT("ESP32_2") ? 1 : Board == TEXT("ESP32_SYSTEMS") ? 2 :
						Board == TEXT("ESP32_1") ? 3 : Board == TEXT("ESP32_3") ? 4 :
						Board == TEXT("ESP32_4") ? 5 : 0;
					if (Port.Role)
					{
						Port.LastReply = Now;
						UnidentifiedPorts.Remove(Port.Path);
						if (Port.Role != PreviousRole)
						{
							FString Firmware;
							Input->TryGetStringField(TEXT("fw"), Firmware);
							UE_LOG(LogTemp, Log, TEXT("Cockpit panel %s connected on %s (firmware %s)"),
								*Board, *Port.Path, Firmware.IsEmpty() ? TEXT("unreported") : *Firmware);
						}
					}
				}
				else if (Type == TEXT("ack") && Port.Role)
				{
					Port.LastReply = Now;
				}
				else if (Type == TEXT("bench") &&
					((Port.Role == 1 && Board == TEXT("ESP32_2")) || (Port.Role == 3 && Board == TEXT("ESP32_1")) ||
					 (Port.Role == 4 && Board == TEXT("ESP32_3")) || (Port.Role == 5 && Board == TEXT("ESP32_4"))))
				{
					Port.LastReply = Now;
					const TSharedPtr<FJsonObject>* Values = nullptr;
					if (Port.Role == 3 && Input->TryGetObjectField(TEXT("outputs"), Values))
					{
						int32 Mask = 0;
						bool bComplete = true;
						for (int32 Lamp = 1; Lamp <= 5; ++Lamp)
						{
							bool bOn = false;
							bComplete &= (*Values)->TryGetBoolField(FString::Printf(TEXT("P1 Light %d"), Lamp), bOn);
							if (bOn) Mask |= 1 << (Lamp - 1);
						}
						if (bComplete && Mask != Port.LastPanel1Lights)
						{
							Port.LastPanel1Lights = Mask;
							UE_LOG(LogTemp, Verbose, TEXT("Panel 1 reported lamp mask %d at %.3f"), Mask, Now);
						}
					}
					if (Input->TryGetObjectField(TEXT("inputs"), Values))
					{
						for (const auto& Pair : (*Values)->Values)
						{
							if (Pair.Value->Type != EJson::Boolean) continue;
							const FString Key(*Pair.Key);
							const bool bOn = Pair.Value->AsBool();
							const bool* Prior = Port.LastInputs.Find(Key);
							if (!Prior || *Prior != bOn)
								Queue(TEXT("control_level"), Key + FString::Printf(TEXT("|%d|%d"), bOn, Prior != nullptr));
							Port.LastInputs.Add(Key, bOn);
						}
					}
					if (Input->TryGetObjectField(TEXT("presses"), Values))
					{
						for (const auto& Pair : (*Values)->Values)
						{
							const FString Key(*Pair.Key);
							if (Pair.Value->Type != EJson::Number || !Key.Contains(TEXT("Button"))) continue;
							const uint32 PressCount = static_cast<uint32>(Pair.Value->AsNumber());
							if (const uint32* Prior = Port.LastPresses.Find(Key); Prior && PressCount > *Prior && PressCount - *Prior <= 32)
								for (uint32 Press = *Prior; Press < PressCount; ++Press) Queue(TEXT("control_press"), Key);
							Port.LastPresses.Add(Key, PressCount);
						}
					}
					if ((Port.Role == 1 || Port.Role == 4) && Input->TryGetObjectField(TEXT("analog"), Values))
					{
						int32 A = 0, B = 0;
						if (Port.Role == 1 && (*Values)->TryGetNumberField(TEXT("P5 Slider 1"), A) &&
							(*Values)->TryGetNumberField(TEXT("P5 Slider 2"), B))
							Queue(TEXT("radar_sliders"), FString::Printf(TEXT("%d,%d"), A, B));
						if (Port.Role == 4 && (*Values)->TryGetNumberField(TEXT("P6 Slider"), A))
							Queue(TEXT("throttle"), FString::FromInt(A));
						for (const auto& Pair : (*Values)->Values)
							if (FString(*Pair.Key).EndsWith(TEXT("Rotary")) && Pair.Value->Type == EJson::Number)
								Queue(TEXT("control_analog"), FString(*Pair.Key) + FString::Printf(TEXT("|%d"), FMath::RoundToInt(Pair.Value->AsNumber())));
					}
				}
				else if (Port.Role == 2 && Type == TEXT("touch") && Board == TEXT("ESP32_SYSTEMS"))
				{
					FString Action;
					Input->TryGetStringField(TEXT("action"), Action);
					FString Page;
					Input->TryGetStringField(TEXT("page"), Page);
					Queue(Action, Page);
				}
			}

			SendPanelMessage(Port.Descriptor, Port.Role == 1 ? Oled : Port.Role == 2 ? Systems : Port.Role ? Dashboard : Hello);
		}
		Busy.Store(false);
	}
};
#endif

void ASpacePilotPawn::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
#if PLATFORM_MAC || PLATFORM_WINDOWS
	if (PanelIO) Async(EAsyncExecution::ThreadPool, [IO = MoveTemp(PanelIO)]() mutable { IO.Reset(); });
#endif
	Super::EndPlay(EndPlayReason);
}

void ASpacePilotPawn::ApplyCockpitThrottle(float Value)
{
	PanelThrottle = FMath::Clamp(Value, 0.f, 1.f);
	LastPanelThrottle = FPlatformTime::Seconds();
	if (const auto* PC = Cast<APlayerController>(GetController()))
	{
		if (const auto* HUD = PC->GetHUD<ASpaceshipHUD>(); HUD && HUD->UsesMainTravelControls())
		{
			Throttle = PanelThrottle;
			ThrottleInput = 0.f;
		}
	}
}

void ASpacePilotPawn::UpdateCockpitPanels(float DeltaSeconds)
{
#if PLATFORM_MAC || PLATFORM_WINDOWS
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC || !PC->IsLocalController()) return;
	auto* HUD = PC->GetHUD<ASpaceshipHUD>();
	if (HUD && HUD->IsDesktopCockpit()) return;
	if (!PanelIO) PanelIO = MakeShared<FPanelIO, ESPMode::ThreadSafe>();
	TPair<FString, FString> Event;
	while (PanelIO->Events.Dequeue(Event))
	{
		const FString& Action = Event.Key;
		const FString& Page = Event.Value;
		if (HUD) HUD->DispatchCockpitAction(Action, Page);
		if (Action == TEXT("page") && (Page == TEXT("overview") || Page == TEXT("engineering") ||
			Page == TEXT("comms") || Page == TEXT("diagnostics") || Page == TEXT("navigation")))
		{
			PanelPage = Page;
		}
	}
	const double Now = FPlatformTime::Seconds();
	if (Now < NextPanelUpdate || PanelIO->Busy.Load()) return;
	NextPanelUpdate = Now + 0.25;
	if (HUD && HUD->UsesMainTravelControls() && Now - LastPanelThrottle < 2.0)
	{
		Throttle = PanelThrottle;
		if (HasSolarFlight())
			SpeedRange = FMath::Clamp(1 + FMath::FloorToInt(PC->GetInputAnalogKeyState(EKeys::Gamepad_RightTriggerAxis) * 10), 1, 10);
	}
	const auto Dashboard = MakeShared<FJsonObject>();
	Dashboard->SetNumberField(TEXT("v"), 1);
	Dashboard->SetStringField(TEXT("type"), TEXT("dashboard"));
	if (HUD)
	{
		HUD->WriteDashboard(*Dashboard);
		HUD->WriteLampOutputs(*Dashboard);
	}
	const int32 Percent = FMath::FloorToInt(Throttle * 100.0f);
	const int32 Speed = HasSolarFlight() ? 0 : FMath::RoundToInt(CurrentSpeed);
	TSharedPtr<FJsonObject> Oled, Systems;
	{
		const auto Output = MakeShared<FJsonObject>();
		Output->SetNumberField(TEXT("v"), 1);
		Output->SetStringField(TEXT("type"), TEXT("display"));
		Output->SetStringField(TEXT("id"), TEXT("panel_5_1in_screen_1"));
		Output->SetNumberField(TEXT("throttle"), Percent);
		Output->SetBoolField(TEXT("dashboard"), Dashboard->GetBoolField(TEXT("dashboard")) || (HUD && HUD->IsFlying()));
		Output->SetNumberField(TEXT("stations"), Dashboard->GetNumberField(TEXT("stations")));
		Output->SetBoolField(TEXT("booting"), Dashboard->GetBoolField(TEXT("booting")));
		if (Dashboard->HasField(TEXT("lamp_outputs")))
			Output->SetObjectField(TEXT("lamp_outputs"), Dashboard->GetObjectField(TEXT("lamp_outputs")).ToSharedRef());
		Output->SetNumberField(TEXT("speed"), Speed);
		if (HasSolarFlight())
		{
			Output->SetNumberField(TEXT("speed_km_s"), CurrentSpeed / 100000.0);
			Output->SetNumberField(TEXT("speed_range"), SpeedRange);
		}
		Output->SetArrayField(TEXT("lines"), {
			MakeShared<FJsonValueString>(FString::Printf(TEXT("THROTTLE %d%%"), Percent)),
			MakeShared<FJsonValueString>(HasSolarFlight() ? FString::Printf(TEXT("%.3f km/s"), CurrentSpeed / 100000.0) : FString::Printf(TEXT("SPEED %d cm/s"), Speed))
		});
		const auto Lamp = MakeShared<FJsonObject>();
		Lamp->SetStringField(TEXT("id"), TEXT("panel_5_22mm_light_1"));
		Lamp->SetBoolField(TEXT("on"), HUD && HUD->IsCoPilotLampOn());
		Output->SetStringField(TEXT("lamp_mode"), TEXT("copilot"));
		Output->SetObjectField(TEXT("lamp"), Lamp);
		Oled = Output;
	}
	{
		const auto Output = MakeShared<FJsonObject>();
		Output->SetNumberField(TEXT("v"), 1);
		Output->SetStringField(TEXT("type"), TEXT("state"));
		Output->SetStringField(TEXT("id"), TEXT("panel_5_3in_screen_1"));
		const auto State = MakeShared<FJsonObject>();
		State->SetStringField(TEXT("panel_page"), PanelPage);
		State->SetStringField(TEXT("message"), Dashboard->GetStringField(TEXT("message")));
		State->SetNumberField(TEXT("radar_range_km"), Dashboard->GetNumberField(TEXT("radar_range_km")));
		State->SetNumberField(TEXT("shields"), Dashboard->GetNumberField(TEXT("shields")));
		State->SetBoolField(TEXT("alarm"), HUD && HUD->UsesMainTravelControls() && !Dashboard->GetStringField(TEXT("action")).IsEmpty());
		State->SetBoolField(TEXT("dashboard"), Dashboard->GetBoolField(TEXT("dashboard")) ||
			(static_cast<int32>(Dashboard->GetNumberField(TEXT("stations"))) & 2) != 0);
		State->SetStringField(TEXT("last_event"), TEXT("ARROWS / WASD: FLIGHT   R: RESET"));
		State->SetNumberField(TEXT("throttle"), Percent);
		State->SetNumberField(TEXT("speed"), Speed);
		WriteSolarTelemetry(*State);
		State->SetNumberField(TEXT("stick_x"), FMath::RoundToInt(PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftX) * 100));
		State->SetNumberField(TEXT("stick_y"), FMath::RoundToInt(PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftY) * 100));
		State->SetNumberField(TEXT("stick_twist"), FMath::RoundToInt(PC->GetInputAnalogKeyState(EKeys::Gamepad_RightX) * 100));
		State->SetNumberField(TEXT("stick_slider"), FMath::RoundToInt(PC->GetInputAnalogKeyState(EKeys::Gamepad_RightTriggerAxis) * 100));
		Output->SetObjectField(TEXT("state"), State);
		Systems = Output;
	}
	PanelIO->Busy.Store(true);
	Async(EAsyncExecution::ThreadPool, [IO = PanelIO, Oled = Oled.ToSharedRef(), Systems = Systems.ToSharedRef(), Dashboard]
	{
		IO->Poll(Oled, Systems, Dashboard);
	});
#endif
}
