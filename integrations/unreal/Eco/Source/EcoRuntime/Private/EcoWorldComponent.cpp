#include "EcoWorldComponent.h"
#include "eco/native.h"
#include "Modules/ModuleManager.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, EcoRuntime)

UEcoWorldComponent::UEcoWorldComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
}

bool UEcoWorldComponent::Check(int32 Status) const
{
    if (Status == ECO_OK) return true;
    UE_LOG(LogTemp, Warning, TEXT("Eco: %s"), UTF8_TO_TCHAR(eco_error()));
    return false;
}

void UEcoWorldComponent::BeginPlay()
{
    Super::BeginPlay();
    if (!World && eco_abi_version() == 1 && eco_api_revision() >= 2) {
        const eco_config_desc Config{Width,Height,static_cast<uint64_t>(Seed),
            static_cast<uint32_t>(DaysPerYear),static_cast<uint32_t>(AnimalLimit),Rainfall,Evaporation,FireChance};
        Check(eco_create_config(&Config,&World));
    }
}

void UEcoWorldComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    eco_destroy(World);
    World = nullptr;
    Super::EndPlay(Reason);
}

void UEcoWorldComponent::OnComponentDestroyed(bool bDestroyingHierarchy)
{
    eco_destroy(World);
    World = nullptr;
    Super::OnComponentDestroyed(bDestroyingHierarchy);
}

void UEcoWorldComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(DeltaTime, TickType, TickFunction);
    if (!World || SecondsPerDay <= 0) return;
    Pending += DeltaTime;
    for (int32 Count = 0; Count < MaxCatchUpDays && Pending >= SecondsPerDay; ++Count)
    {
        if (!Check(eco_step(World, 1))) break;
        Pending -= SecondsPerDay;
        OnDayAdvanced.Broadcast();
        if (!World) break;
    }
}

int32 UEcoWorldComponent::RegisterPlant(int32 Layer, double Growth, double Opacity)
{
    eco_plant_desc Desc{};
    uint32_t Id = 0;
    if (!Check(eco_default_plant(&Desc))) return 0;
    Desc.stratum = static_cast<uint32>(Layer); Desc.growth = Growth; Desc.opacity = Opacity;
    return Check(eco_add_plant(World, &Desc, &Id)) ? static_cast<int32>(Id) : 0;
}

int32 UEcoWorldComponent::RegisterAnimal(int32 Diet, int32 BrowseMask)
{
    eco_animal_desc Desc{};
    uint32_t Id = 0;
    if (!Check(eco_default_animal(&Desc))) return 0;
    Desc.diet = static_cast<uint32>(Diet); Desc.browse_mask = static_cast<uint32>(BrowseMask);
    return Check(eco_add_animal(World, &Desc, &Id)) ? static_cast<int32>(Id) : 0;
}

bool UEcoWorldComponent::Plant(int32 X, int32 Y, int32 Species, double Biomass)
{
    return Check(eco_plant_at(World, X, Y, static_cast<uint32>(Species), Biomass));
}

int64 UEcoWorldComponent::SpawnAnimal(int32 X, int32 Y, int32 Species)
{
    uint64_t Id = 0;
    return Check(eco_spawn(World, X, Y, static_cast<uint32>(Species), &Id)) ? static_cast<int64>(Id) : 0;
}

bool UEcoWorldComponent::ReadCell(int32 X, int32 Y, FEcoCell& Cell)
{
    eco_cell_view View{};
    if (!Check(eco_read_cell(World, X, Y, &View))) return false;
    Cell.Water = View.water; Cell.Ground = View.biomass[0]; Cell.Shrub = View.biomass[1];
    Cell.Understory = View.biomass[2]; Cell.Canopy = View.biomass[3];
    Cell.Snow = View.snow; Cell.Burning = View.fire != 0;
    return true;
}

int32 UEcoWorldComponent::RegisterPlantDefinition(const FEcoPlantDefinition& D)
{
    const eco_plant_desc Value{D.Growth,D.WaterNeed,D.SeedChance,D.MaxBiomass,D.MinTemperature,D.MaxTemperature,
        D.CompetitiveStrength,D.ShadeTolerance,D.Opacity,D.Flammability,D.SeedDormancy,
        D.PollinatorDependence,D.SeasonalGrowth,D.RootDepth,static_cast<uint32_t>(D.Layer)};
    uint32_t Id = 0;
    return Check(eco_add_plant(World,&Value,&Id)) ? static_cast<int32>(Id) : 0;
}
int32 UEcoWorldComponent::RegisterAnimalDefinition(const FEcoAnimalDefinition& D)
{
    const eco_animal_desc Value{D.Metabolism,D.Thirst,D.FoodGain,D.ReproductionChance,D.AttackChance,D.PreferredTemperature,
        D.Pollination,D.Sociability,D.Migration,D.Susceptibility,D.Recovery,static_cast<uint32_t>(D.Diet),
        static_cast<uint32_t>(D.PreferredBiome),static_cast<uint32_t>(D.Maturity),static_cast<uint32_t>(D.Lifespan),static_cast<uint32_t>(D.BrowseMask)};
    uint32_t Id = 0;
    return Check(eco_add_animal(World,&Value,&Id)) ? static_cast<int32>(Id) : 0;
}
int32 UEcoWorldComponent::RegisterBiome(double TemperatureOffset,double Rain,double Evaporation,double Fertility,double MovementCost,double FireSusceptibility)
{
    const eco_biome_desc Value{TemperatureOffset,Rain,Evaporation,Fertility,MovementCost,FireSusceptibility};
    uint32_t Id=0;
    return Check(eco_add_biome(World,&Value,&Id)) ? static_cast<int32>(Id) : 0;
}
bool UEcoWorldComponent::SetBiome(int32 X,int32 Y,int32 Biome) { return Check(eco_set_biome(World,X,Y,Biome)); }
bool UEcoWorldComponent::SetTerrain(int32 X,int32 Y,double Elevation,double Water,double Nutrients) { return Check(eco_terrain(World,X,Y,Elevation,Water,Nutrients)); }
bool UEcoWorldComponent::SetSoil(int32 X,int32 Y,double Permeability,double Groundwater,double Organic) { return Check(eco_soil(World,X,Y,Permeability,Groundwater,Organic)); }
bool UEcoWorldComponent::SetWeather(double Rain,double Evaporation,double Temperature) { return Check(eco_weather(World,Rain,Evaporation,Temperature)); }
bool UEcoWorldComponent::SetPredation(int32 Predator,int32 Prey,double Suitability) { return Check(eco_set_predation(World,Predator,Prey,Suitability)); }
bool UEcoWorldComponent::SetBarrier(int32 X,int32 Y,double Cost) { return Check(eco_set_barrier(World,X,Y,Cost)); }
bool UEcoWorldComponent::SetMigrationRoute(int32 Species,FIntPoint Summer,FIntPoint Winter) { return Check(eco_set_migration_route(World,Species,Summer.X,Summer.Y,Winter.X,Winter.Y)); }
bool UEcoWorldComponent::ClearMigrationRoute(int32 Species) { return Check(eco_clear_migration_route(World,Species)); }
bool UEcoWorldComponent::Sow(int32 X,int32 Y,int32 Species,double Quantity) { return Check(eco_seed_at(World,X,Y,Species,Quantity)); }
bool UEcoWorldComponent::Infect(int64 Id,double Severity) { return Check(eco_infect(World,static_cast<uint64_t>(Id),Severity)); }
bool UEcoWorldComponent::RemoveAnimal(int64 Id) { return Check(eco_remove(World,static_cast<uint64_t>(Id))); }
bool UEcoWorldComponent::Ignite(int32 X,int32 Y) { return Check(eco_ignite(World,X,Y)); }
bool UEcoWorldComponent::Extinguish(int32 X,int32 Y) { return Check(eco_extinguish(World,X,Y)); }
bool UEcoWorldComponent::Harvest(int32 X,int32 Y,int32 Layer,double Amount,double& Taken) { return Check(eco_harvest(World,X,Y,Layer,Amount,&Taken)); }

bool UEcoWorldComponent::ReadStand(int32 X,int32 Y,int32 Layer,FEcoStand& Stand)
{
    eco_stand_view V{};
    if (!Check(eco_read_stand(World,X,Y,Layer,&V))) return false;
    Stand.Species=V.species; Stand.SeedSpecies=V.seed_species; Stand.Biomass=V.biomass;
    Stand.Seeds=V.seeds; Stand.Light=V.light;
    return true;
}
bool UEcoWorldComponent::ReadRegion(FIntPoint Min,FIntPoint Max,FEcoRegion& Region)
{
    eco_region_view V{};
    if (!Check(eco_read_region(World,Min.X,Min.Y,Max.X,Max.Y,&V))) return false;
    Region.Day=static_cast<int64>(V.day); Region.Ground=V.layer_biomass[0]; Region.Shrub=V.layer_biomass[1];
    Region.Understory=V.layer_biomass[2]; Region.Canopy=V.layer_biomass[3];
    Region.Water=V.water; Region.Nutrients=V.nutrients; Region.Litter=V.litter;
    Region.Snow=V.snow; Region.Groundwater=V.groundwater; Region.Organic=V.organic;
    Region.PlantDiversity=V.plant_diversity; Region.Burning=V.burning; Region.Infected=V.infected; Region.Animals=V.animals;
    return true;
}
bool UEcoWorldComponent::ReadPopulation(FIntPoint Min,FIntPoint Max,int32 Species,int32& Count)
{
    uint32_t Value=0;
    if (!Check(eco_read_population(World,Min.X,Min.Y,Max.X,Max.Y,Species,&Value))) return false;
    Count=static_cast<int32>(Value);
    return true;
}
bool UEcoWorldComponent::ReadHydrology(FEcoHydrology& Hydrology)
{
    eco_hydrology_view V{};
    if (!Check(eco_read_hydrology(World,&V))) return false;
    Hydrology.Precipitation=V.precipitation; Hydrology.Evaporation=V.evaporation; Hydrology.Overflow=V.overflow;
    Hydrology.Infiltration=V.infiltration; Hydrology.PlantUptake=V.plant_uptake;
    Hydrology.Drinking=V.drinking; Hydrology.FireLoss=V.fire_loss;
    return true;
}
bool UEcoWorldComponent::ReadAnimals(TArray<FEcoAnimal>& Animals)
{
    uint32_t Count=0;
    if (!Check(eco_animal_count(World,&Count)) || Count>MAX_int32) return false;
    TArray<FEcoAnimal> Result;
    Result.Reserve(static_cast<int32>(Count));
    for (uint32_t Index=0;Index<Count;++Index) {
        eco_animal_view View{};
        if (!Check(eco_read_animal(World,Index,&View))) return false;
        FEcoAnimal A;
        A.Id=static_cast<int64>(View.id); A.Species=View.species; A.Position=FIntPoint(View.x,View.y);
        A.Age=View.age; A.Energy=View.energy; A.Hydration=View.hydration; A.Infection=View.infection; A.Immunity=View.immunity;
        Result.Add(A);
    }
    Animals=MoveTemp(Result);
    return true;
}
bool UEcoWorldComponent::ReadEvents(TArray<FEcoEvent>& Events)
{
    uint32_t Count=0;
    if (!Check(eco_event_count(World,&Count)) || Count>MAX_int32) return false;
    TArray<FEcoEvent> Result;
    Result.Reserve(static_cast<int32>(Count));
    for (uint32_t Index=0;Index<Count;++Index) {
        eco_event_view View{};
        if (!Check(eco_read_event(World,Index,&View))) return false;
        FEcoEvent E;
        E.Subject=static_cast<int64>(View.subject); E.Other=static_cast<int64>(View.other);
        E.Position=FIntPoint(View.x,View.y); E.Kind=View.kind;
        Result.Add(E);
    }
    Events=MoveTemp(Result);
    return true;
}
bool UEcoWorldComponent::AdvanceDay()
{
    if (!Check(eco_step(World, 1))) return false;
    OnDayAdvanced.Broadcast();
    return true;
}

bool UEcoWorldComponent::Save(TArray<uint8>& Bytes)
{
    uint64_t Size = 0;
    if (!Check(eco_save(World, nullptr, 0, &Size)) || Size > MAX_int32) return false;
    TArray<uint8> Result;
    Result.SetNumUninitialized(static_cast<int32>(Size));
    if (!Check(eco_save(World, reinterpret_cast<char*>(Result.GetData()), Size, &Size))) return false;
    Bytes = MoveTemp(Result);
    return true;
}

bool UEcoWorldComponent::Restore(const TArray<uint8>& Bytes)
{
    eco_world* Restored = nullptr;
    if (!Check(eco_load(reinterpret_cast<const char*>(Bytes.GetData()), Bytes.Num(), &Restored))) return false;
    eco_destroy(World);
    World = Restored;
    Pending = 0;
    return true;
}
