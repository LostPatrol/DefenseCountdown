// Generate the standalone Defense Countdown Blueprint packages.
#pragma once

#include "Commandlets/Commandlet.h"
#include "DefenseAuthor.generated.h"

UCLASS()
class UDefenseAuthorCommandlet : public UCommandlet
{
    GENERATED_BODY()
public:
    // Author the play assets or emit their filtered registry.
    virtual int32 Main(const FString& Params) override;
};
