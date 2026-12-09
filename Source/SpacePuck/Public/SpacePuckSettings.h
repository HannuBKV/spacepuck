#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "SpacePuckSettings.generated.h"

/**
 * SpacePuck settings — Edit > Editor Preferences > Plugins > Space Mouse.
 * Saved to Config/DefaultEditorPerProjectUserSettings.ini (per project).
 */
UCLASS(config = EditorPerProjectUserSettings, defaultconfig, meta = (DisplayName = "Space Mouse"))
class SPACEPUCK_API USpacePuckSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	USpacePuckSettings();

	virtual FName GetCategoryName() const override;

	/** Master switch. */
	UPROPERTY(EditAnywhere, config, Category = "General")
	bool bEnabled = true;

	/** Camera translation in cm/s at full puck deflection. */
	UPROPERTY(EditAnywhere, config, Category = "General", meta = (ClampMin = "1.0", UIMin = "25.0", UIMax = "12000.0"))
	float TranslationSpeed = 1200.0f;

	/** Camera rotation in deg/s at full deflection of the rotation axes. */
	UPROPERTY(EditAnywhere, config, Category = "General", meta = (ClampMin = "1.0", UIMin = "5.0", UIMax = "720.0"))
	float RotationSpeed = 90.0f;

	/** Fraction of travel around the rest position that is ignored. */
	UPROPERTY(EditAnywhere, config, Category = "General", meta = (ClampMin = "0.0", ClampMax = "0.5"))
	float Deadzone = 0.03f;

	/** 1 = linear, higher = finer control near the centre. */
	UPROPERTY(EditAnywhere, config, Category = "General", meta = (ClampMin = "1.0", ClampMax = "4.0"))
	float ResponseCurve = 2.0f;

	/** Also drive the camera when the editor window is not the focused OS window. */
	UPROPERTY(EditAnywhere, config, Category = "General")
	bool bActWhenEditorUnfocused = false;

	// -- Axis inversions -----------------------------------------------------
	// Translation only: the puck's rotation axes are ignored by this plugin.
	// X = right/left, Y = push away / pull towards you, Z = up/down.

	UPROPERTY(EditAnywhere, config, Category = "Invert Axes")
	bool bInvertTranslationX = false;

	/** Push away = forward. Enable if pushing the cap moves the camera backwards. */
	UPROPERTY(EditAnywhere, config, Category = "Invert Axes")
	bool bInvertTranslationY = true;

	/** Lift up = up. Enable if pressing the cap down moves the camera up. */
	UPROPERTY(EditAnywhere, config, Category = "Invert Axes")
	bool bInvertTranslationZ = true;

	// -- Rotation axes -------------------------------------------------------
	// Yaw   = twist the cap like a dial (about the vertical axis): camera turns left/right.
	// Pitch = tilt the cap forward/back: camera looks up/down.
	// Roll  = lean the cap sideways: camera banks.

	UPROPERTY(EditAnywhere, config, Category = "Rotation")
	bool bEnableYaw = true;

	UPROPERTY(EditAnywhere, config, Category = "Rotation")
	bool bEnablePitch = true;

	UPROPERTY(EditAnywhere, config, Category = "Rotation")
	bool bEnableRoll = false;

	UPROPERTY(EditAnywhere, config, Category = "Rotation")
	bool bInvertYaw = false;

	/** Tilt cap forward = look down. Enable if tilting forward looks up instead. */
	UPROPERTY(EditAnywhere, config, Category = "Rotation")
	bool bInvertPitch = false;

	UPROPERTY(EditAnywhere, config, Category = "Rotation")
	bool bInvertRoll = false;
};
