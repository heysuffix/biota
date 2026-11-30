#include "EcoCoupledComponent.h"
#include "eco/system_native.h"
#include "Misc/Paths.h"

namespace
{
constexpr int32 CoupledMaxFrame = 256 * 1024 * 1024 + 24;
constexpr int32 CoupledMaxJournal = 4 * 1024 * 1024 + 24;

bool CoupledChecked(int32 Status)
{
    if (Status == ECO_OK) return true;
    UE_LOG(LogTemp, Warning, TEXT("Eco Coupled: %s"), UTF8_TO_TCHAR(eco_sim_error()));
    return false;
}
bool CoupledClock(const eco_sim* World, uint64_t& Revision)
{
    uint64_t Day=0, Cells=0, Individuals=0;
    return World && CoupledChecked(eco_sim_get_clock(World, &Revision, &Day, &Cells, &Individuals));
}
bool CoupledFits(uint64_t Value) { return Value <= static_cast<uint64_t>(MAX_int64); }
}

bool UEcoCoupledComponent::Replace(eco_sim* Next)
{
    if (!Next) return false;
    eco_sim_destroy(Simulation);
    Simulation = Next;
    return true;
}

bool UEcoCoupledComponent::LoadResident(const TArray<uint8>& Bytes)
{
    if (!IsInGameThread() || Bytes.Num()<24 || Bytes.Num()>CoupledMaxFrame || eco_sim_abi()!=1) return false;
    eco_sim* Next=nullptr;
    return CoupledChecked(eco_sim_load(Bytes.GetData(), Bytes.Num(), &Next)) && Replace(Next);
}
bool UEcoCoupledComponent::CreateFromLandscape(const TArray<uint8>& Bytes, int32 PopulationCapacity)
{
    if (!IsInGameThread() || Bytes.Num()<24 || Bytes.Num()>CoupledMaxFrame || PopulationCapacity<1 || PopulationCapacity>1000000 || eco_sim_abi()!=1) return false;
    eco_sim* Next=nullptr;
    return CoupledChecked(eco_sim_from_land(Bytes.GetData(), Bytes.Num(), PopulationCapacity, &Next)) && Replace(Next);
}
bool UEcoCoupledComponent::OpenAtlas(const FString& Catalog, const FString& Scratch, int32 FaunaCachePages)
{
    if (!IsInGameThread() || Catalog.IsEmpty() || Scratch.IsEmpty() || FaunaCachePages<0 || FaunaCachePages>1024 || eco_sim_abi()!=1) return false;
    const FString FullCatalog=FPaths::ConvertRelativePathToFull(Catalog);
    const FString FullScratch=FPaths::ConvertRelativePathToFull(Scratch);
    eco_sim* Next=nullptr;
    return CoupledChecked(eco_sim_open_catalog(TCHAR_TO_UTF8(*FullCatalog), TCHAR_TO_UTF8(*FullScratch), 1, FaunaCachePages, &Next)) && Replace(Next);
}
bool UEcoCoupledComponent::SaveAtlas(const FString& Catalog) const
{
    uint64_t Revision=0;
    if (!IsInGameThread() || Catalog.IsEmpty() || !CoupledClock(Simulation, Revision)) return false;
    const FString FullCatalog=FPaths::ConvertRelativePathToFull(Catalog);
    return CoupledChecked(eco_sim_save_catalog(Simulation, Revision, TCHAR_TO_UTF8(*FullCatalog), 1));
}
bool UEcoCoupledComponent::SaveResident(TArray<uint8>& Bytes) const
{
    uint64_t Revision=0, Size=0, Written=0;
    if (!IsInGameThread() || !CoupledClock(Simulation, Revision) ||
        !CoupledChecked(eco_sim_save(Simulation, Revision, nullptr, 0, &Size)) || Size<24 || Size>CoupledMaxFrame) return false;
    TArray<uint8> Next; Next.SetNumUninitialized(static_cast<int32>(Size));
    if (!CoupledChecked(eco_sim_save(Simulation, Revision, Next.GetData(), Size, &Written)) || Written!=Size) return false;
    Bytes=MoveTemp(Next); return true;
}
bool UEcoCoupledComponent::AdvanceDay(int32 Workers)
{
    uint64_t Revision=0;
    return IsInGameThread() && Workers>=1 && Workers<=64 && CoupledClock(Simulation, Revision) &&
        CoupledChecked(eco_sim_step(Simulation, Revision, Workers));
}
bool UEcoCoupledComponent::Replay(const TArray<uint8>& Journal, int32 Workers)
{
    uint64_t Revision=0;
    return IsInGameThread() && Workers>=1 && Workers<=64 && Journal.Num()>=24 && Journal.Num()<=CoupledMaxJournal &&
        CoupledClock(Simulation, Revision) && CoupledChecked(eco_sim_replay(Simulation, Revision, Journal.GetData(), Journal.Num(), Workers));
}
bool UEcoCoupledComponent::ReadInfo(FEcoCoupledInfo& Info) const
{
    eco_sim_info V{};
    if (!IsInGameThread() || !Simulation || !CoupledChecked(eco_sim_get_info(Simulation, &V)) ||
        !CoupledFits(V.day) || !CoupledFits(V.revision) || !CoupledFits(V.cells) || !CoupledFits(V.individuals) || !CoupledFits(V.aggregated) ||
        !CoupledFits(V.water) || !CoupledFits(V.carbon) || !CoupledFits(V.nitrogen)) return false;
    FEcoCoupledInfo Next;
    Next.Day=V.day; Next.Revision=V.revision; Next.Cells=V.cells; Next.Individuals=V.individuals; Next.Aggregated=V.aggregated;
    Next.Water=V.water; Next.Carbon=V.carbon; Next.Nitrogen=V.nitrogen; Next.IsAtlas=V.mode==ECO_SIM_ATLAS;
    Info=Next; return true;
}
bool UEcoCoupledComponent::ReadCells(const TArray<FIntPoint>& Positions, TArray<FEcoCoupledCell>& Cells) const
{
    uint64_t Revision=0;
    if (!IsInGameThread() || Positions.Num()>4096 || !CoupledClock(Simulation, Revision)) return false;
    TArray<eco_sim_coord> Points; TArray<eco_land_cell> Values; TArray<uint8> Present;
    Points.Reserve(Positions.Num()); Values.SetNumZeroed(Positions.Num()); Present.SetNumZeroed(Positions.Num());
    for (const auto& P:Positions) Points.Add({P.X,P.Y});
    if (!CoupledChecked(eco_sim_read_cells(Simulation, Revision, Points.GetData(), Points.Num(), Values.GetData(), Present.GetData()))) return false;
    TArray<FEcoCoupledCell> Next; Next.Reserve(Positions.Num());
    for (int32 I=0; I<Positions.Num(); ++I)
    {
        const auto& V=Values[I];
        if (!CoupledFits(V.surface) || !CoupledFits(V.groundwater)) return false;
        FEcoCoupledCell C; C.Position=Positions[I]; C.Present=Present[I]!=0; C.Elevation=V.elevation;
        C.Surface=V.surface; C.Groundwater=V.groundwater; C.Fire=V.fire; C.Cohorts=V.cohort_count;
        Next.Add(C);
    }
    Cells=MoveTemp(Next); return true;
}
bool UEcoCoupledComponent::ReadAnimals(int64 Offset, int32 Capacity, TArray<FEcoCoupledAnimal>& Animals) const
{
    uint64_t Revision=0, Written=0;
    if (!IsInGameThread() || Offset<0 || Capacity<1 || Capacity>4096 || !CoupledClock(Simulation, Revision)) return false;
    TArray<eco_sim_individual> Values; Values.SetNumUninitialized(Capacity);
    if (!CoupledChecked(eco_sim_read_animals(Simulation, Revision, Offset, Values.GetData(), Capacity, &Written)) || Written>static_cast<uint64_t>(Capacity)) return false;
    TArray<FEcoCoupledAnimal> Next; Next.Reserve(static_cast<int32>(Written));
    for (uint64_t I=0; I<Written; ++I)
    {
        const auto& V=Values[static_cast<int32>(I)]; const auto& A=V.animal;
        if (!CoupledFits(A.carbon) || !CoupledFits(A.nitrogen) || !CoupledFits(A.energy)) return false;
        FEcoCoupledAnimal Row; Row.Slot=V.handle.slot; Row.Generation=V.handle.generation; Row.Species=A.species;
        Row.FixedX=A.x; Row.FixedY=A.y; Row.Carbon=A.carbon; Row.Nitrogen=A.nitrogen; Row.Energy=A.energy; Next.Add(Row);
    }
    Animals=MoveTemp(Next); return true;
}
void UEcoCoupledComponent::ResetSimulation()
{
    if (IsInGameThread()) { eco_sim_destroy(Simulation); Simulation=nullptr; }
}
void UEcoCoupledComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    ResetSimulation(); Super::EndPlay(Reason);
}
void UEcoCoupledComponent::BeginDestroy()
{
    eco_sim_destroy(Simulation); Simulation=nullptr; Super::BeginDestroy();
}
