#include "EcoLandscapeComponent.h"
#include "eco/land_native.h"

namespace
{
constexpr int32 MaxFrame = 256 * 1024 * 1024 + 24;
constexpr int32 MaxJournal = 4 * 1024 * 1024 + 24;
bool Checked(int32 Status)
{
    if (Status == ECO_OK) return true;
    UE_LOG(LogTemp, Warning, TEXT("Eco Landscape: %s"), UTF8_TO_TCHAR(eco_land_error()));
    return false;
}
}

bool UEcoLandscapeComponent::LoadCheckpoint(const TArray<uint8>& Bytes)
{
    if (!IsInGameThread() || Bytes.Num() < 24 || Bytes.Num() > MaxFrame || eco_land_abi() != 1) return false;
    eco_land* Next = nullptr;
    if (!Checked(eco_land_load(Bytes.GetData(), Bytes.Num(), &Next))) return false;
    eco_land_destroy(Landscape);
    Landscape = Next;
    return true;
}

bool UEcoLandscapeComponent::SaveCheckpoint(TArray<uint8>& Bytes) const
{
    if (!IsInGameThread() || !Landscape) return false;
    eco_land_info Info{};
    uint64_t Size = 0;
    if (!Checked(eco_land_get_info(Landscape, &Info)) ||
        !Checked(eco_land_save(Landscape, Info.revision, nullptr, 0, &Size)) || Size < 24 || Size > MaxFrame) return false;
    TArray<uint8> Next;
    Next.SetNumUninitialized(static_cast<int32>(Size));
    uint64_t Written = 0;
    if (!Checked(eco_land_save(Landscape, Info.revision, Next.GetData(), Size, &Written)) || Written != Size) return false;
    Bytes = MoveTemp(Next);
    return true;
}

bool UEcoLandscapeComponent::AdvanceDay(int32 Workers)
{
    if (!IsInGameThread() || !Landscape || Workers < 1 || Workers > 64) return false;
    eco_land_info Info{};
    return Checked(eco_land_get_info(Landscape, &Info)) && Checked(eco_land_step(Landscape, Info.revision, Workers));
}

bool UEcoLandscapeComponent::ReplayJournal(const TArray<uint8>& Bytes, int32 Workers)
{
    if (!IsInGameThread() || !Landscape || Workers < 1 || Workers > 64 || Bytes.Num() < 24 || Bytes.Num() > MaxJournal) return false;
    eco_land_info Info{};
    return Checked(eco_land_get_info(Landscape, &Info)) &&
        Checked(eco_land_replay(Landscape, Info.revision, Bytes.GetData(), Bytes.Num(), Workers));
}

bool UEcoLandscapeComponent::ReadInfo(FEcoLandscapeInfo& Out) const
{
    if (!IsInGameThread() || !Landscape) return false;
    eco_land_info Info{};
    if (!Checked(eco_land_get_info(Landscape, &Info)) || Info.day > static_cast<uint64_t>(MAX_int64)) return false;
    FEcoLandscapeInfo Next;
    Next.Day = Info.day; Next.Cells = Info.cell_count; Next.Water = Info.water;
    Next.Carbon = Info.carbon; Next.Nitrogen = Info.nitrogen;
    Out = Next;
    return true;
}

void UEcoLandscapeComponent::ResetLandscape()
{
    if (!IsInGameThread()) return;
    eco_land_destroy(Landscape);
    Landscape = nullptr;
}

void UEcoLandscapeComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    ResetLandscape();
    Super::EndPlay(Reason);
}

void UEcoLandscapeComponent::BeginDestroy()
{
    eco_land_destroy(Landscape);
    Landscape = nullptr;
    Super::BeginDestroy();
}
