#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "RoyalClawsBuildCommandlet.generated.h"

UCLASS()
class URoyalClawsBuildCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	URoyalClawsBuildCommandlet();
	virtual int32 Main(const FString& Params) override;
};
