#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "EcoLandscapeComponent.generated.h"

struct eco_land;

USTRUCT(BlueprintType)
struct FEcoLandscapeInfo
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="Eco") int64 Day = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") int64 Cells = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") int64 Water = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") int64 Carbon = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") int64 Nitrogen = 0;
};

UCLASS(ClassGroup=(Eco), meta=(BlueprintSpawnableComponent))
class ECORUNTIME_API UEcoLandscapeComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintCallable, Category="Eco|Landscape") bool LoadCheckpoint(const TArray<uint8>& Bytes);
    UFUNCTION(BlueprintCallable, Category="Eco|Landscape") bool SaveCheckpoint(TArray<uint8>& Bytes) const;
    UFUNCTION(BlueprintCallable, Category="Eco|Landscape") bool AdvanceDay(int32 Workers=1);
    UFUNCTION(BlueprintCallable, Category="Eco|Landscape") bool ReplayJournal(const TArray<uint8>& Bytes, int32 Workers=1);
    UFUNCTION(BlueprintCallable, Category="Eco|Landscape") bool ReadInfo(FEcoLandscapeInfo& Out) const;
    UFUNCTION(BlueprintCallable, Category="Eco|Landscape") void ResetLandscape();
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void BeginDestroy() override;
private:
    eco_land* Landscape = nullptr;
};
