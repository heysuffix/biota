#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "EcoWorldComponent.generated.h"

struct eco_world;

USTRUCT(BlueprintType)
struct FEcoCell
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="Eco") double Water = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") double Ground = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") double Shrub = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") double Understory = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") double Canopy = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") double Snow = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") bool Burning = false;
};

USTRUCT(BlueprintType)
struct FEcoAnimal
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="Eco") int64 Id = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") int32 Species = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") FIntPoint Position;
    UPROPERTY(BlueprintReadOnly, Category="Eco") int32 Age = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") double Energy = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") double Hydration = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") double Infection = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") double Immunity = 0;
};

USTRUCT(BlueprintType)
struct FEcoEvent
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="Eco") int64 Subject = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") int64 Other = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") FIntPoint Position;
    UPROPERTY(BlueprintReadOnly, Category="Eco") int32 Kind = 0;
};

USTRUCT(BlueprintType)
struct FEcoPlantDefinition
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") int32 Layer = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") double Growth = 0.04;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") double WaterNeed = 0.03;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") double SeedChance = 0.02;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") double MaxBiomass = 1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") double MinTemperature = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") double MaxTemperature = 40;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") double CompetitiveStrength = 1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") double ShadeTolerance = 1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") double Opacity = 0.5;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") double Flammability = 0.55;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") double SeedDormancy = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") double PollinatorDependence = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") double SeasonalGrowth = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") double RootDepth = 0;
};

USTRUCT(BlueprintType)
struct FEcoAnimalDefinition
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") int32 Diet = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") double Metabolism = 0.035;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") double Thirst = 0.04;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") double FoodGain = 0.35;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") double ReproductionChance = 0.02;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") double AttackChance = 0.4;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") double PreferredTemperature = 20;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") int32 PreferredBiome = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") int32 Maturity = 20;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") int32 Lifespan = 400;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") int32 BrowseMask = 1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") double Pollination = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") double Sociability = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") double Migration = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") double Susceptibility = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") double Recovery = 0.1;
};

USTRUCT(BlueprintType)
struct FEcoStand
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="Eco") int32 Species = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") int32 SeedSpecies = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") double Biomass = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") double Seeds = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") double Light = 0;
};

USTRUCT(BlueprintType)
struct FEcoRegion
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="Eco") int64 Day = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") double Ground = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") double Shrub = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") double Understory = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") double Canopy = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") double Water = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") double Nutrients = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") double Litter = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") double Snow = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") double Groundwater = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") double Organic = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") double PlantDiversity = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") int32 Burning = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") int32 Infected = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") int32 Animals = 0;
};

USTRUCT(BlueprintType)
struct FEcoHydrology
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="Eco") double Precipitation = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") double Evaporation = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") double Overflow = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") double Infiltration = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") double PlantUptake = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") double Drinking = 0;
    UPROPERTY(BlueprintReadOnly, Category="Eco") double FireLoss = 0;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FEcoDayAdvanced);

UCLASS(ClassGroup=(Simulation), meta=(BlueprintSpawnableComponent))
class ECORUNTIME_API UEcoWorldComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UEcoWorldComponent();
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") int32 Width = 64;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") int32 Height = 64;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") int64 Seed = 1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") int32 DaysPerYear = 360;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") int32 AnimalLimit = 10000;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") double Rainfall = 0.035;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") double Evaporation = 0.025;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco") double FireChance = 0.0001;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco", meta=(ClampMin="0.01")) double SecondsPerDay = 1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eco", meta=(ClampMin="1")) int32 MaxCatchUpDays = 4;
    UPROPERTY(BlueprintAssignable, Category="Eco") FEcoDayAdvanced OnDayAdvanced;

    UFUNCTION(BlueprintCallable, Category="Eco") int32 RegisterPlant(int32 Layer, double Growth, double Opacity);
    UFUNCTION(BlueprintCallable, Category="Eco") int32 RegisterAnimal(int32 Diet, int32 BrowseMask);
    UFUNCTION(BlueprintCallable, Category="Eco") bool Plant(int32 X, int32 Y, int32 Species, double Biomass);
    UFUNCTION(BlueprintCallable, Category="Eco") int64 SpawnAnimal(int32 X, int32 Y, int32 Species);
    UFUNCTION(BlueprintCallable, Category="Eco") bool ReadCell(int32 X, int32 Y, FEcoCell& Cell);
    UFUNCTION(BlueprintCallable, Category="Eco") int32 RegisterPlantDefinition(const FEcoPlantDefinition& Definition);
    UFUNCTION(BlueprintCallable, Category="Eco") int32 RegisterAnimalDefinition(const FEcoAnimalDefinition& Definition);
    UFUNCTION(BlueprintCallable, Category="Eco") int32 RegisterBiome(double TemperatureOffset, double Rain, double Evaporation, double Fertility, double MovementCost, double FireSusceptibility);
    UFUNCTION(BlueprintCallable, Category="Eco") bool SetBiome(int32 X, int32 Y, int32 Biome);
    UFUNCTION(BlueprintCallable, Category="Eco") bool SetTerrain(int32 X, int32 Y, double Elevation, double Water, double Nutrients);
    UFUNCTION(BlueprintCallable, Category="Eco") bool SetSoil(int32 X, int32 Y, double Permeability, double Groundwater, double Organic);
    UFUNCTION(BlueprintCallable, Category="Eco") bool SetWeather(double Rain, double Evaporation, double Temperature);
    UFUNCTION(BlueprintCallable, Category="Eco") bool SetPredation(int32 Predator, int32 Prey, double Suitability);
    UFUNCTION(BlueprintCallable, Category="Eco") bool SetBarrier(int32 X, int32 Y, double Cost);
    UFUNCTION(BlueprintCallable, Category="Eco") bool SetMigrationRoute(int32 Species, FIntPoint Summer, FIntPoint Winter);
    UFUNCTION(BlueprintCallable, Category="Eco") bool ClearMigrationRoute(int32 Species);
    UFUNCTION(BlueprintCallable, Category="Eco") bool Sow(int32 X, int32 Y, int32 Species, double Quantity);
    UFUNCTION(BlueprintCallable, Category="Eco") bool Infect(int64 Id, double Severity);
    UFUNCTION(BlueprintCallable, Category="Eco") bool RemoveAnimal(int64 Id);
    UFUNCTION(BlueprintCallable, Category="Eco") bool Ignite(int32 X, int32 Y);
    UFUNCTION(BlueprintCallable, Category="Eco") bool Extinguish(int32 X, int32 Y);
    UFUNCTION(BlueprintCallable, Category="Eco") bool Harvest(int32 X, int32 Y, int32 Layer, double Amount, double& Taken);
    UFUNCTION(BlueprintCallable, Category="Eco") bool ReadStand(int32 X, int32 Y, int32 Layer, FEcoStand& Stand);
    UFUNCTION(BlueprintCallable, Category="Eco") bool ReadRegion(FIntPoint Min, FIntPoint Max, FEcoRegion& Region);
    UFUNCTION(BlueprintCallable, Category="Eco") bool ReadPopulation(FIntPoint Min, FIntPoint Max, int32 Species, int32& Count);
    UFUNCTION(BlueprintCallable, Category="Eco") bool ReadHydrology(FEcoHydrology& Hydrology);
    UFUNCTION(BlueprintCallable, Category="Eco") bool ReadAnimals(TArray<FEcoAnimal>& Animals);
    UFUNCTION(BlueprintCallable, Category="Eco") bool ReadEvents(TArray<FEcoEvent>& Events);
    UFUNCTION(BlueprintCallable, Category="Eco") bool AdvanceDay();
    UFUNCTION(BlueprintCallable, Category="Eco") bool Save(TArray<uint8>& Bytes);
    UFUNCTION(BlueprintCallable, Category="Eco") bool Restore(const TArray<uint8>& Bytes);

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void OnComponentDestroyed(bool bDestroyingHierarchy) override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
private:
    eco_world* World = nullptr;
    double Pending = 0;
    bool Check(int32 Status) const;
};
