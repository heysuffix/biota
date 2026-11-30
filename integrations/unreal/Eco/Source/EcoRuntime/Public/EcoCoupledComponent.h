#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "EcoCoupledComponent.generated.h"

struct eco_sim;

USTRUCT(BlueprintType)
struct FEcoCoupledInfo
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="Eco") int64 Day = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") int64 Revision = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") int64 Cells = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") int64 Individuals = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") int64 Aggregated = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") int64 Water = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") int64 Carbon = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") int64 Nitrogen = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") bool IsAtlas = false;
};

USTRUCT(BlueprintType)
struct FEcoCoupledCell
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="Eco") FIntPoint Position = FIntPoint::ZeroValue;
    UPROPERTY(BlueprintReadOnly, Category="Eco") bool Present = false;
    UPROPERTY(BlueprintReadOnly, Category="Eco") int32 Elevation = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") int64 Surface = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") int64 Groundwater = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") int32 Fire = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") int32 Cohorts = 0;
};

USTRUCT(BlueprintType)
struct FEcoCoupledAnimal
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="Eco") int64 Slot = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") int64 Generation = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") int64 Species = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") int64 FixedX = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") int64 FixedY = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") int64 Carbon = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") int64 Nitrogen = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") int64 Energy = 0;
};

UCLASS(ClassGroup=(Eco), meta=(BlueprintSpawnableComponent))
class ECORUNTIME_API UEcoCoupledComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintCallable, Category="Eco|Coupled") bool LoadResident(const TArray<uint8>& Bytes);
    UFUNCTION(BlueprintCallable, Category="Eco|Coupled") bool CreateFromLandscape(const TArray<uint8>& Bytes, int32 PopulationCapacity = 4096);
    UFUNCTION(BlueprintCallable, Category="Eco|Coupled") bool OpenAtlas(const FString& Catalog, const FString& Scratch, int32 FaunaCachePages = 8);
    UFUNCTION(BlueprintCallable, Category="Eco|Coupled") bool SaveAtlas(const FString& Catalog) const;
    UFUNCTION(BlueprintCallable, Category="Eco|Coupled") bool SaveResident(TArray<uint8>& Bytes) const;
    UFUNCTION(BlueprintCallable, Category="Eco|Coupled") bool AdvanceDay(int32 Workers = 1);
    UFUNCTION(BlueprintCallable, Category="Eco|Coupled") bool Replay(const TArray<uint8>& Journal, int32 Workers = 1);
    UFUNCTION(BlueprintCallable, Category="Eco|Coupled") bool ReadInfo(FEcoCoupledInfo& Info) const;
    UFUNCTION(BlueprintCallable, Category="Eco|Coupled") bool ReadCells(const TArray<FIntPoint>& Positions, TArray<FEcoCoupledCell>& Cells) const;
    UFUNCTION(BlueprintCallable, Category="Eco|Coupled") bool ReadAnimals(int64 Offset, int32 Capacity, TArray<FEcoCoupledAnimal>& Animals) const;
    UFUNCTION(BlueprintCallable, Category="Eco|Coupled") void ResetSimulation();
protected:
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void BeginDestroy() override;
private:
    eco_sim* Simulation = nullptr;
    bool Replace(eco_sim* Next);
};
