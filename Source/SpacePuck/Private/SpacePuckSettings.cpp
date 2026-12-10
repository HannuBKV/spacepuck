#include "SpacePuckSettings.h"

USpacePuckSettings::USpacePuckSettings()
{
	CategoryName = TEXT("Plugins");
	SectionName = TEXT("Space Mouse");

	SpeedSteps = { 0.25f, 0.5f, 1.0f, 2.0f, 4.0f };
}

FName USpacePuckSettings::GetCategoryName() const
{
	return TEXT("Plugins");
}
