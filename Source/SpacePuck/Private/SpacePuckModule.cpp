// SpacePuck — drives the focused Unreal Editor viewport camera from a 3Dconnexion
// space mouse by reading the HID device directly through hidapi (hidraw backend).
// No 3DxWare, no libspnav, no MCRO.

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"
#include "Containers/Ticker.h"
#include "HAL/Runnable.h"
#include "HAL/RunnableThread.h"
#include "HAL/PlatformProcess.h"
#include "Editor.h"
#include "LevelEditor.h"
#include "IAssetViewport.h"
#include "EditorViewportClient.h"
#include "SpacePuckSettings.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Widgets/Notifications/SNotificationList.h"

#include <atomic>
#include "hidapi/hidapi.h"

DEFINE_LOG_CATEGORY_STATIC(LogSpacePuck, Log, All);

/**
 * One reader thread per plugin. Owns the hidapi device, keeps the latest axis
 * values. The HID reports (decoded from the device's report descriptor) are:
 *   report 1 : X, Y, Z        as 3 x int16 LE, range +-350
 *   report 2 : Rx, Ry, Rz     as 3 x int16 LE, range +-350
 *   report 3 : 2 buttons packed in the low bits of byte 1
 */
class FHidPuckReader : public FRunnable
{
public:
	struct FState
	{
		int16 Tx = 0, Ty = 0, Tz = 0;
		int16 Rx = 0, Ry = 0, Rz = 0;
		uint8 Buttons = 0;
	};

	FHidPuckReader() = default;
	virtual ~FHidPuckReader() override { Disconnect(); }

	bool IsConnected() const { return bConnected.load(std::memory_order_relaxed); }

	FState Snapshot() const
	{
		FState S;
		S.Tx = (int16)Tx.load(std::memory_order_relaxed);
		S.Ty = (int16)Ty.load(std::memory_order_relaxed);
		S.Tz = (int16)Tz.load(std::memory_order_relaxed);
		S.Rx = (int16)Rx.load(std::memory_order_relaxed);
		S.Ry = (int16)Ry.load(std::memory_order_relaxed);
		S.Rz = (int16)Rz.load(std::memory_order_relaxed);
		S.Buttons = (uint8)Buttons.load(std::memory_order_relaxed);
		return S;
	}

	// FRunnable
	virtual uint32 Run() override
	{
		uint32 ConnectFailures = 0;
		while (!bStop.load(std::memory_order_relaxed))
		{
			if (!Device)
			{
				if (!Connect())
				{
					// Back off: 0.5 s for the first few tries, then 5 s.
					FPlatformProcess::Sleep(ConnectFailures++ < 10 ? 0.5f : 5.0f);
					continue;
				}
				ConnectFailures = 0;
			}

			unsigned char Buffer[64];
			const int Received = hid_read_timeout(Device, Buffer, sizeof(Buffer), 100);
			if (Received < 0)
			{
				UE_LOG(LogSpacePuck, Warning, TEXT("hid_read failed, device went away"));
				Disconnect();
				continue;
			}
			if (Received < 3)
			{
				continue;
			}

			auto ReadI16 = [](const unsigned char* P) -> int16
			{
				return (int16)(uint16)((uint16)P[0] | ((uint16)P[1] << 8));
			};

			switch (Buffer[0])
			{
			case 1:
				if (Received >= 7)
				{
					Tx.store(ReadI16(Buffer + 1), std::memory_order_relaxed);
					Ty.store(ReadI16(Buffer + 3), std::memory_order_relaxed);
					Tz.store(ReadI16(Buffer + 5), std::memory_order_relaxed);
				}
				break;
			case 2:
				if (Received >= 7)
				{
					Rx.store(ReadI16(Buffer + 1), std::memory_order_relaxed);
					Ry.store(ReadI16(Buffer + 3), std::memory_order_relaxed);
					Rz.store(ReadI16(Buffer + 5), std::memory_order_relaxed);
				}
				break;
			case 3:
				Buttons.store(Buffer[1], std::memory_order_relaxed);
				break;
			default:
				break;
			}
		}

		Disconnect();
		return 0;
	}

	virtual void Stop() override { bStop.store(true, std::memory_order_relaxed); }

private:
	bool Connect()
	{
		if (hid_init() != 0)
		{
			UE_LOG(LogSpacePuck, Error, TEXT("hid_init() failed"));
			return false;
		}

		hid_device_info* List = hid_enumerate(0x256F, 0x0000);
		hid_device* Opened = nullptr;
		int32 Seen = 0;
		for (hid_device_info* It = List; It != nullptr; It = It->next)
		{
			// Multi-axis controller usage page: this is the puck itself, not its
			// vendor config interface.
			++Seen;
			const bool bIsMultiAxis = (It->usage_page == 0x01 && It->usage == 0x08);
			if (bIsMultiAxis || Opened == nullptr)
			{
				Opened = hid_open_path(It->path);
				if (Opened)
				{
					const FString DevicePath = UTF8_TO_TCHAR(It->path ? It->path : "?");
					UE_LOG(LogSpacePuck, Log, TEXT("Opened 3Dconnexion device %04x:%04x at %s"),
						It->vendor_id, It->product_id, *DevicePath);
					if (bIsMultiAxis)
					{
						break;
					}
				}
			}
		}
		hid_free_enumeration(List);

		if (!Opened)
		{
			if (Seen > 0)
			{
				static bool bWarnedOnce = false;
				if (!bWarnedOnce)
				{
					bWarnedOnce = true;
					UE_LOG(LogSpacePuck, Warning,
						TEXT("%d 3Dconnexion HID interface(s) visible but none could be opened — "
							 "usually a permissions problem. Install /etc/udev/rules.d/90-3dconnexion.rules "
							 "(sudo ~/.local/src/spacenavd/install-spacenavd.sh) and replug the device."),
						Seen);
				}
			}
			return false;
		}

		hid_set_nonblocking(Opened, 0);
		Device = Opened;
		bConnected.store(true, std::memory_order_relaxed);
		return true;
	}

	void Disconnect()
	{
		if (Device)
		{
			hid_close(Device);
			Device = nullptr;
			hid_exit();
		}
		bConnected.store(false, std::memory_order_relaxed);
		Tx = Ty = Tz = Rx = Ry = Rz = 0;
		Buttons = 0;
	}

	hid_device* Device = nullptr;
	std::atomic<bool> bStop{ false };
	std::atomic<bool> bConnected{ false };
	std::atomic<int32> Tx{ 0 }, Ty{ 0 }, Tz{ 0 }, Rx{ 0 }, Ry{ 0 }, Rz{ 0 };
	std::atomic<int32> Buttons{ 0 };
};

class FSpacePuckModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		Reader = MakeUnique<FHidPuckReader>();
		ReaderThread = FRunnableThread::Create(Reader.Get(), TEXT("SpacePuckReader"), 0, TPri_BelowNormal);
		TickHandle = FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateRaw(this, &FSpacePuckModule::Tick), 0.0f);

		const USpacePuckSettings* Settings = GetDefault<USpacePuckSettings>();
		UE_LOG(LogSpacePuck, Log,
			TEXT("SpacePuck ready. Settings: Edit > Editor Preferences > Plugins > Space Mouse. ")
			TEXT("translation=%g cm/s rotation=%g deg/s yaw/pitch/roll=%d/%d/%d invertT=(%d,%d,%d)"),
			Settings->TranslationSpeed, Settings->RotationSpeed,
			Settings->bEnableYaw, Settings->bEnablePitch, Settings->bEnableRoll,
			Settings->bInvertTranslationX, Settings->bInvertTranslationY, Settings->bInvertTranslationZ);

		// Start at 1x if the ladder has it, otherwise the step closest to 1x.
		SpeedStepIndex = 0;
		for (int32 Index = 0; Index < Settings->SpeedSteps.Num(); ++Index)
		{
			const float Step = Settings->SpeedSteps[Index];
			if (FMath::IsNearlyEqual(Step, 1.0f))
			{
				SpeedStepIndex = Index;
				break;
			}
			if (FMath::Abs(Step - 1.0f) < FMath::Abs(Settings->SpeedSteps[SpeedStepIndex] - 1.0f))
			{
				SpeedStepIndex = Index;
			}
		}
		UE_LOG(LogSpacePuck, Log, TEXT("Speed buttons: %s, %d steps, starting at %gx"),
			Settings->bEnableSpeedButtons ? TEXT("on") : TEXT("off"),
			Settings->SpeedSteps.Num(), GetSpeedMultiplier(Settings));
	}

	virtual void ShutdownModule() override
	{
		if (TickHandle.IsValid())
		{
			FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
			TickHandle.Reset();
		}
		if (ReaderThread)
		{
			ReaderThread->Kill(true);
			delete ReaderThread;
			ReaderThread = nullptr;
		}
		Reader.Reset();
	}

private:
	static FEditorViewportClient* GetActiveViewportClient()
	{
		FLevelEditorModule* LevelEditor = FModuleManager::GetModulePtr<FLevelEditorModule>("LevelEditor");
		if (!LevelEditor)
		{
			return nullptr;
		}
		TSharedPtr<IAssetViewport> AssetViewport = LevelEditor->GetFirstActiveViewport();
		if (!AssetViewport.IsValid())
		{
			return nullptr;
		}
		return &AssetViewport->GetAssetViewportClient();
	}

	float GetSpeedMultiplier(const USpacePuckSettings* Settings) const
	{
		if (!Settings->bEnableSpeedButtons || !Settings->SpeedSteps.IsValidIndex(SpeedStepIndex))
		{
			return 1.0f;
		}
		return FMath::Clamp(Settings->SpeedSteps[SpeedStepIndex], 0.05f, 50.0f);
	}

	/**
	 * Puck side buttons step the speed ladder. Report 3 carries the buttons in the low bits:
	 * bit 0 = left, bit 1 = right. Edge-triggered, so holding a button steps once.
	 */
	void HandleButtons(uint8 Buttons, const USpacePuckSettings* Settings)
	{
		const uint8 Pressed = (uint8)(Buttons & ~LastButtons);
		LastButtons = Buttons;

		if (Pressed == 0 || !Settings->bEnableSpeedButtons || Settings->SpeedSteps.Num() == 0)
		{
			return;
		}

		int32 Delta = 0;
		if (Pressed & 0x1)
		{
			--Delta;	// left button: slower
		}
		if (Pressed & 0x2)
		{
			++Delta;	// right button: faster
		}
		if (Delta == 0)
		{
			return;
		}

		const int32 Count = Settings->SpeedSteps.Num();
		SpeedStepIndex = ((SpeedStepIndex + Delta) % Count + Count) % Count;

		const float Multiplier = GetSpeedMultiplier(Settings);
		UE_LOG(LogSpacePuck, Log, TEXT("Speed step %d/%d -> %gx"), SpeedStepIndex + 1, Count, Multiplier);

		FNotificationInfo Info(FText::FromString(FString::Printf(TEXT("SpaceMouse speed: %gx"), Multiplier)));
		Info.ExpireDuration = 1.5f;
		Info.bUseSuccessFailIcons = false;
		if (TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info))
		{
			Item->SetCompletionState(SNotificationItem::CS_Success);
		}
	}

	bool Tick(float DeltaTime)
	{
		const USpacePuckSettings* Settings = GetDefault<USpacePuckSettings>();
		if (!Reader.IsValid() || !Settings || !Settings->bEnabled || DeltaTime <= 0.0f)
		{
			return true;
		}

		if (!Settings->bActWhenEditorUnfocused && !FSlateApplication::Get().IsActive())
		{
			return true;
		}

		const FHidPuckReader::FState State = Reader->Snapshot();

		// Side buttons cycle the speed ladder; handled before the "any motion?" test.
		HandleButtons(State.Buttons, Settings);
		const float SpeedMultiplier = GetSpeedMultiplier(Settings);
		const auto Shape = [Settings](int16 Raw, bool bInvert) -> float
		{
			float Normalized = FMath::Clamp((float)Raw / 350.0f, -1.0f, 1.0f);
			if (FMath::Abs(Normalized) < Settings->Deadzone)
			{
				return 0.0f;
			}
			Normalized = FMath::Sign(Normalized) * FMath::Pow(FMath::Abs(Normalized), FMath::Max(Settings->ResponseCurve, 1.0f));
			return bInvert ? -Normalized : Normalized;
		};

		const float TX = Shape(State.Tx, Settings->bInvertTranslationX);
		const float TY = Shape(State.Ty, Settings->bInvertTranslationY);
		const float TZ = Shape(State.Tz, Settings->bInvertTranslationZ);
		const bool bDoTranslation = (TX != 0.0f || TY != 0.0f || TZ != 0.0f);

		// Rotation: raw Rz = twist about the vertical axis (yaw), Rx = pitch, Ry = roll.
		const float YawIn = Settings->bEnableYaw ? Shape(State.Rz, Settings->bInvertYaw) : 0.0f;
		const float PitchIn = Settings->bEnablePitch ? Shape(State.Rx, Settings->bInvertPitch) : 0.0f;
		const float RollIn = Settings->bEnableRoll ? Shape(State.Ry, Settings->bInvertRoll) : 0.0f;
		const bool bDoRotation = (YawIn != 0.0f || PitchIn != 0.0f || RollIn != 0.0f);

		if (!bDoTranslation && !bDoRotation)
		{
			return true;
		}

		FEditorViewportClient* ViewportClient = GetActiveViewportClient();
		if (!ViewportClient)
		{
			return true;
		}

		const FRotator ViewRotation = ViewportClient->GetViewRotation();
		const FRotationMatrix RotationMatrix(ViewRotation);
		const FVector Forward = RotationMatrix.GetScaledAxis(EAxis::X);
		const FVector Right = RotationMatrix.GetScaledAxis(EAxis::Y);
		const FVector Up = RotationMatrix.GetScaledAxis(EAxis::Z);

		// Translation — puck X = right, puck Y = push away from you, puck Z = up.
		if (bDoTranslation)
		{
			const float Step = Settings->TranslationSpeed * SpeedMultiplier * DeltaTime;
			const FVector Offset = (Right * TX + Forward * TY + Up * TZ) * Step;
			ViewportClient->SetViewLocation(ViewportClient->GetViewLocation() + Offset);
		}

		// Rotation — each axis is opt-in; yaw is the dial twist about the vertical axis.
		if (bDoRotation)
		{
			const float RotationStep = Settings->RotationSpeed * SpeedMultiplier * DeltaTime;
			FRotator NewRotation = ViewRotation;
			if (PitchIn != 0.0f)
			{
				NewRotation.Pitch = FMath::Clamp(ViewRotation.Pitch + PitchIn * RotationStep, -89.9f, 89.9f);
			}
			if (YawIn != 0.0f)
			{
				NewRotation.Yaw = ViewRotation.Yaw + YawIn * RotationStep;
			}
			if (RollIn != 0.0f)
			{
				NewRotation.Roll = ViewRotation.Roll + RollIn * RotationStep;
			}
			ViewportClient->SetViewRotation(NewRotation);
		}

		ViewportClient->Invalidate();
		return true;
	}

	TUniquePtr<FHidPuckReader> Reader;
	FRunnableThread* ReaderThread = nullptr;
	FTSTicker::FDelegateHandle TickHandle;

	/** Index into USpacePuckSettings::SpeedSteps, stepped by the puck's side buttons. */
	int32 SpeedStepIndex = 0;
	/** Previous button bits, for edge detection. */
	uint8 LastButtons = 0;
};

IMPLEMENT_MODULE(FSpacePuckModule, SpacePuck)
