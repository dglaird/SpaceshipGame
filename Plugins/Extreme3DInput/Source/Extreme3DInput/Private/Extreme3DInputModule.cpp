#include "CoreMinimal.h"
#include "IInputDevice.h"
#include "IInputDeviceModule.h"
#include "GenericPlatform/GenericApplicationMessageHandler.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "Async/Async.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/ScopeLock.h"
#include "GenericPlatform/InputDeviceRegistry.h"
#include "Modules/ModuleManager.h"

#if PLATFORM_MAC
#include <IOKit/hid/IOHIDKeys.h>
#include <IOKit/hid/IOHIDLib.h>
#include <IOKit/hid/IOHIDUsageTables.h>

namespace
{
	constexpr int32 LogitechVendorId = 0x046D;
	constexpr int32 Extreme3DProProductId = 0xC215;
	constexpr int32 JoystickControllerId = 0;

	const FGamepadKeyNames::Type JoystickButtonKeys[] = {
		FGamepadKeyNames::FaceButtonBottom,
		FGamepadKeyNames::FaceButtonRight,
		FGamepadKeyNames::FaceButtonLeft,
		FGamepadKeyNames::FaceButtonTop,
		FGamepadKeyNames::LeftShoulder,
		FGamepadKeyNames::RightShoulder,
		FGamepadKeyNames::SpecialRight,
		FGamepadKeyNames::SpecialLeft,
		FGamepadKeyNames::LeftThumb,
		FGamepadKeyNames::RightThumb,
		FGamepadKeyNames::LeftTriggerThreshold,
		FGamepadKeyNames::RightTriggerThreshold
	};

	const FGamepadKeyNames::Type HatKeys[] = {
		FGamepadKeyNames::DPadUp,
		FGamepadKeyNames::DPadRight,
		FGamepadKeyNames::DPadDown,
		FGamepadKeyNames::DPadLeft
	};

	class FExtreme3DInputDevice final : public IInputDevice
	{
	public:
		explicit FExtreme3DInputDevice(const TSharedRef<FGenericApplicationMessageHandler>& InMessageHandler)
			: MessageHandler(InMessageHandler)
		{
			IPlatformInputDeviceMapper::Get().RemapControllerIdToPlatformUserAndDevice(
				JoystickControllerId, UserId, DeviceId);
			Worker = Async(EAsyncExecution::Thread, [this] { RunWorker(); });
		}

		virtual ~FExtreme3DInputDevice() override
		{
			bStopWorker.Store(true);
			Worker.Wait();
		}

		virtual void Tick(float DeltaTime) override {}

		virtual void SendControllerEvents() override
		{
			FJoystickState State;
			{
				FScopeLock Lock(&StateLock);
				State = PublishedState;
			}
			if (State.bConnected != bGameThreadConnected)
			{
				UpdateConnection(State.bConnected);
			}
			else if (!State.bConnected)
			{
				return;
			}

			MessageHandler->OnControllerAnalog(FGamepadKeyNames::LeftAnalogX, UserId, DeviceId, State.StickX);
			MessageHandler->OnControllerAnalog(FGamepadKeyNames::LeftAnalogY, UserId, DeviceId, State.StickY);
			const float Twist = FMath::Abs(State.TwistZ) >= FMath::Abs(State.TwistRz) ? State.TwistZ : State.TwistRz;
			MessageHandler->OnControllerAnalog(FGamepadKeyNames::RightAnalogX, UserId, DeviceId, Twist);
			MessageHandler->OnControllerAnalog(FGamepadKeyNames::RightTriggerAnalog, UserId, DeviceId, State.Throttle);

			for (int32 Index = 0; Index < UE_ARRAY_COUNT(JoystickButtonKeys); ++Index)
			{
				if (State.CurrentButtons[Index] != LastButtons[Index])
				{
					if (State.CurrentButtons[Index])
					{
						MessageHandler->OnControllerButtonPressed(JoystickButtonKeys[Index], UserId, DeviceId, false);
					}
					else
					{
						MessageHandler->OnControllerButtonReleased(JoystickButtonKeys[Index], UserId, DeviceId, false);
					}
					LastButtons[Index] = State.CurrentButtons[Index];
				}
			}

			bool CurrentHatButtons[UE_ARRAY_COUNT(HatKeys)] = {};
			if (State.Hat >= 0)
			{
				CurrentHatButtons[0] = State.Hat == 0 || State.Hat == 1 || State.Hat == 7;
				CurrentHatButtons[1] = State.Hat == 1 || State.Hat == 2 || State.Hat == 3;
				CurrentHatButtons[2] = State.Hat == 3 || State.Hat == 4 || State.Hat == 5;
				CurrentHatButtons[3] = State.Hat == 5 || State.Hat == 6 || State.Hat == 7;
			}
			for (int32 Index = 0; Index < UE_ARRAY_COUNT(HatKeys); ++Index)
			{
				if (CurrentHatButtons[Index] != LastHatButtons[Index])
				{
					if (CurrentHatButtons[Index])
					{
						MessageHandler->OnControllerButtonPressed(HatKeys[Index], UserId, DeviceId, false);
					}
					else
					{
						MessageHandler->OnControllerButtonReleased(HatKeys[Index], UserId, DeviceId, false);
					}
					LastHatButtons[Index] = CurrentHatButtons[Index];
				}
			}
		}

		virtual void SetMessageHandler(const TSharedRef<FGenericApplicationMessageHandler>& InMessageHandler) override
		{
			MessageHandler = InMessageHandler;
		}

		virtual bool Exec(UWorld* InWorld, const TCHAR* Cmd, FOutputDevice& Ar) override { return false; }
		virtual void SetChannelValue(int32 ControllerId, FForceFeedbackChannelType ChannelType, float Value) override {}
		virtual void SetChannelValues(int32 ControllerId, const FForceFeedbackValues& Values) override {}
		virtual bool IsGamepadAttached() const override { return bGameThreadConnected; }

	private:
		struct FJoystickState
		{
			float StickX = 0.0f;
			float StickY = 0.0f;
			float TwistZ = 0.0f;
			float TwistRz = 0.0f;
			float Throttle = 0.0f;
			int32 Hat = -1;
			bool CurrentButtons[UE_ARRAY_COUNT(JoystickButtonKeys)] = {};
			bool bConnected = false;
		};

		void RunWorker()
		{
			OpenManager();
			double NextDiscoveryTime = 0.0;
			FJoystickState State;
			while (!bStopWorker.Load())
			{
				const double Now = FPlatformTime::Seconds();
				if (!Device && Now >= NextDiscoveryTime)
				{
					NextDiscoveryTime = Now + 1.0;
					DiscoverDevice();
				}
				if (Device && !ReadState(State))
				{
					CloseDevice();
					State = {};
					NextDiscoveryTime = FPlatformTime::Seconds() + 1.0;
				}
				{
					FScopeLock Lock(&StateLock);
					PublishedState = State;
				}
				FPlatformProcess::SleepNoStats(1.0f / 120.0f);
			}
			CloseDevice();
			if (Manager)
			{
				IOHIDManagerClose(Manager, kIOHIDOptionsTypeNone);
				CFRelease(Manager);
			}
		}

		bool ReadState(FJoystickState& State)
		{
			if (!Elements)
			{
				return false;
			}
			const CFIndex ElementCount = CFArrayGetCount(Elements);
			for (CFIndex Index = 0; Index < ElementCount; ++Index)
			{
				IOHIDElementRef Element = (IOHIDElementRef)CFArrayGetValueAtIndex(Elements, Index);
				const IOHIDElementType Type = IOHIDElementGetType(Element);
				if (Type < kIOHIDElementTypeInput_Misc || Type > kIOHIDElementTypeInput_ScanCodes)
				{
					continue;
				}

				IOHIDValueRef ValueRef = nullptr;
				const double ReadStart = FPlatformTime::Seconds();
				const IOReturn Result = IOHIDDeviceGetValue(Device, Element, &ValueRef);
				const double ReadSeconds = FPlatformTime::Seconds() - ReadStart;
				if (ReadSeconds >= 0.25)
				{
					UE_LOG(LogTemp, Warning, TEXT("Extreme3DInput HID read stalled %.0f ms (page %u, usage %u, result %d)."),
						ReadSeconds * 1000.0, IOHIDElementGetUsagePage(Element), IOHIDElementGetUsage(Element), Result);
					if (ReadSeconds >= 1.0)
					{
						return false;
					}
				}
				if (Result == kIOReturnNoDevice || Result == kIOReturnNotAttached)
				{
					return false;
				}
				if (Result != kIOReturnSuccess || !ValueRef)
				{
					continue;
				}

				const uint32 UsagePage = IOHIDElementGetUsagePage(Element);
				const uint32 Usage = IOHIDElementGetUsage(Element);
				const int32 Value = (int32)IOHIDValueGetIntegerValue(ValueRef);
				if (UsagePage == kHIDPage_Button && Usage >= 1 && Usage <= UE_ARRAY_COUNT(JoystickButtonKeys))
				{
					State.CurrentButtons[Usage - 1] = Value != 0;
				}
				else if (UsagePage == kHIDPage_GenericDesktop)
				{
					switch (Usage)
					{
					case kHIDUsage_GD_X: State.StickX = ReadCenteredAxis(Element, Value); break;
					case kHIDUsage_GD_Y: State.StickY = -ReadCenteredAxis(Element, Value); break;
					case kHIDUsage_GD_Z: State.TwistZ = ReadCenteredAxis(Element, Value); break;
					case kHIDUsage_GD_Rz: State.TwistRz = ReadCenteredAxis(Element, Value); break;
					// On this joystick, moving the throttle slider upward decreases the
					// HID value, so invert it to expose up = 100% to Unreal.
					case kHIDUsage_GD_Slider: State.Throttle = 1.0f - ReadUnipolarAxis(Element, Value); break;
					case kHIDUsage_GD_Hatswitch:
						State.Hat = Value - IOHIDElementGetLogicalMin(Element);
						if (State.Hat < 0 || State.Hat > 7) State.Hat = -1;
						break;
					}
				}
			}
			State.bConnected = true;
			return true;
		}

		void UpdateConnection(bool bConnected)
		{
			bGameThreadConnected = bConnected;
			IPlatformInputDeviceMapper::Get().Internal_MapInputDeviceToUser(DeviceId, UserId,
				bConnected ? EInputDeviceConnectionState::Connected : EInputDeviceConnectionState::Disconnected);
			if (bConnected)
			{
				FInputDeviceDescriptor Descriptor;
				Descriptor.HardwareDeviceHandle = DeviceId;
				Descriptor.InputDeviceName = FName(TEXT("LogitechExtreme3DPro"));
				Descriptor.HardwareDeviceIdentifier = FName(TEXT("Mac_LogitechExtreme3DPro"));
				FInputDeviceRegistry::RegisterDevice(Descriptor);
				UE_LOG(LogTemp, Log, TEXT("Extreme 3D Pro detected (VID 046D, PID C215)"));
			}
		}

		void OpenManager()
		{
			Manager = IOHIDManagerCreate(kCFAllocatorDefault, kIOHIDOptionsTypeNone);
			if (!Manager)
			{
				return;
			}

			CFNumberRef Vendor = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &LogitechVendorId);
			CFNumberRef Product = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &Extreme3DProProductId);
			const void* Keys[] = { CFSTR(kIOHIDVendorIDKey), CFSTR(kIOHIDProductIDKey) };
			const void* Values[] = { Vendor, Product };
			CFDictionaryRef Matching = CFDictionaryCreate(kCFAllocatorDefault, Keys, Values, 2,
				&kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
			IOHIDManagerSetDeviceMatching(Manager, Matching);
			const IOReturn OpenResult = IOHIDManagerOpen(Manager, kIOHIDOptionsTypeNone);
			CFRelease(Matching);
			CFRelease(Vendor);
			CFRelease(Product);
			if (OpenResult != kIOReturnSuccess)
			{
				UE_LOG(LogTemp, Warning, TEXT("Extreme3DInput could not open the macOS HID manager (error %d)."), OpenResult);
			}
		}

		void DiscoverDevice()
		{
			if (!Manager || Device)
			{
				return;
			}
			CFSetRef Devices = IOHIDManagerCopyDevices(Manager);
			if (!Devices)
			{
				return;
			}
			const CFIndex DeviceCount = CFSetGetCount(Devices);
			TArray<const void*> DeviceRefs;
			DeviceRefs.SetNum(DeviceCount);
			if (DeviceCount > 0)
			{
				CFSetGetValues(Devices, DeviceRefs.GetData());
			}
			for (const void* Candidate : DeviceRefs)
			{
				IOHIDDeviceRef CandidateDevice = (IOHIDDeviceRef)Candidate;
				if (IOHIDDeviceOpen(CandidateDevice, kIOHIDOptionsTypeNone) == kIOReturnSuccess)
				{
					Device = (IOHIDDeviceRef)CFRetain(CandidateDevice);
					Elements = IOHIDDeviceCopyMatchingElements(Device, nullptr, kIOHIDOptionsTypeNone);

					break;
				}
			}
			CFRelease(Devices);
			if (!Device)
			{
				UE_LOG(LogTemp, Verbose, TEXT("Extreme3DInput is waiting for Logitech Extreme 3D Pro (VID 046D, PID C215)."));
			}
		}

		void CloseDevice()
		{
			if (Elements)
			{
				CFRelease(Elements);
				Elements = nullptr;
			}
			if (Device)
			{
				IOHIDDeviceClose(Device, kIOHIDOptionsTypeNone);
				CFRelease(Device);
				Device = nullptr;
			}
		}

		static float ReadCenteredAxis(IOHIDElementRef Element, int32 Value)
		{
			const double Min = IOHIDElementGetLogicalMin(Element);
			const double Max = IOHIDElementGetLogicalMax(Element);
			return Max > Min ? FMath::Clamp((float)(2.0 * (Value - Min) / (Max - Min) - 1.0), -1.0f, 1.0f) : 0.0f;
		}

		static float ReadUnipolarAxis(IOHIDElementRef Element, int32 Value)
		{
			const double Min = IOHIDElementGetLogicalMin(Element);
			const double Max = IOHIDElementGetLogicalMax(Element);
			return Max > Min ? FMath::Clamp((float)((Value - Min) / (Max - Min)), 0.0f, 1.0f) : 0.0f;
		}

		TSharedRef<FGenericApplicationMessageHandler> MessageHandler;
		FPlatformUserId UserId = PLATFORMUSERID_NONE;
		FInputDeviceId DeviceId = INPUTDEVICEID_NONE;
		IOHIDManagerRef Manager = nullptr;
		IOHIDDeviceRef Device = nullptr;
		CFArrayRef Elements = nullptr;
		FCriticalSection StateLock;
		FJoystickState PublishedState;
		TAtomic<bool> bStopWorker{false};
		TFuture<void> Worker;
		bool bGameThreadConnected = false;
		bool LastButtons[UE_ARRAY_COUNT(JoystickButtonKeys)] = {};
		bool LastHatButtons[UE_ARRAY_COUNT(HatKeys)] = {};
	};

	class FExtreme3DInputModule final : public IInputDeviceModule
	{
	public:
		virtual TSharedPtr<IInputDevice> CreateInputDevice(const TSharedRef<FGenericApplicationMessageHandler>& InMessageHandler) override
		{
			if (FParse::Param(FCommandLine::Get(), TEXT("NoExtreme3DInput")))
			{
				return nullptr;
			}
			return MakeShared<FExtreme3DInputDevice>(InMessageHandler);
		}
	};
}

IMPLEMENT_MODULE(FExtreme3DInputModule, Extreme3DInput)
#else
IMPLEMENT_MODULE(FDefaultModuleImpl, Extreme3DInput)
#endif
