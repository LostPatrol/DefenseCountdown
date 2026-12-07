// Generate the standalone Salvage Countdown Blueprint packages.
#pragma once

#include "Commandlets/Commandlet.h"
#include "SalvageAuthor.generated.h"

UCLASS()
class USalvageAuthorCommandlet : public UCommandlet
{
    GENERATED_BODY()
public:
    // Author the play assets or emit their filtered registry.
    virtual int32 Main(const FString& Params) override;
};
