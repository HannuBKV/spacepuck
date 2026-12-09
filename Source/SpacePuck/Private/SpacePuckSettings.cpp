#include "SpacePuckSettings.h"

USpacePuckSettings::USpacePuckSettings()
{
	CategoryName = TEXT("Plugins");
	SectionName = TEXT("Space Mouse");
}

FName USpacePuckSettings::GetCategoryName() const
{
	return TEXT("Plugins");
}
