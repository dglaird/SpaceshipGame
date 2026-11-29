#pragma once
#include "CoreMinimal.h"

struct FCrewWorkbook
{
	using FRow = TArray<FString>;
	using FSheet = TArray<FRow>;
	static bool Save(const FString& Path, const FSheet& Runs, const FSheet& Seats, const FSheet& Profiles);
};
