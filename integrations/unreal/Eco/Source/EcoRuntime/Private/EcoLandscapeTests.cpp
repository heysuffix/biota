#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "EcoLandscapeComponent.h"
#include "EcoCoupledComponent.h"
#include "UObject/StrongObjectPtr.h"
#include "eco/land_native.h"

namespace
{
bool MakeFrame(TArray<uint8>& Bytes)
{
    eco_land* World = nullptr;
    eco_land_config Config{};
    eco_land_cell Cell{};
    if (eco_land_default_config(&Config) != ECO_OK) return false;
    Config.ignition = 0;
    if (eco_land_create(&Config, &World) != ECO_OK) return false;
    uint64_t Size = 0;
    bool Ok = eco_land_default_cell(&Cell) == ECO_OK;
    Cell.surface = 100;
    Ok = Ok && eco_land_insert(World, 0, &Cell) == ECO_OK &&
        eco_land_save(World, 1, nullptr, 0, &Size) == ECO_OK && Size <= MAX_int32;
    if (Ok)
    {
        Bytes.SetNumUninitialized(static_cast<int32>(Size));
        uint64_t Written = 0;
        Ok = eco_land_save(World, 1, Bytes.GetData(), Size, &Written) == ECO_OK && Written == Size;
    }
    eco_land_destroy(World);
    return Ok;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEcoLandscapeContinuation, "Eco.Landscape.NativeContinuation",
    EAutomationTestFlags::ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FEcoLandscapeContinuation::RunTest(const FString& Parameters)
{
    (void)Parameters;
    TArray<uint8> Initial, A, B;
    if (!TestTrue(TEXT("Create native checkpoint"), MakeFrame(Initial))) return false;
    TStrongObjectPtr<UEcoLandscapeComponent> Left(NewObject<UEcoLandscapeComponent>());
    TStrongObjectPtr<UEcoLandscapeComponent> Right(NewObject<UEcoLandscapeComponent>());
    if (!TestTrue(TEXT("Load both components"), Left->LoadCheckpoint(Initial) && Right->LoadCheckpoint(Initial))) return false;
    if (!TestTrue(TEXT("Advance both components"), Left->AdvanceDay(1) && Right->AdvanceDay(4))) return false;
    if (!TestTrue(TEXT("Save both components"), Left->SaveCheckpoint(A) && Right->SaveCheckpoint(B))) return false;
    TestTrue(TEXT("Deterministic checkpoint"), A == B);
    TArray<uint8> Bad = A;
    Bad.Last() ^= 1;
    TestFalse(TEXT("Reject corrupted frame"), Left->LoadCheckpoint(Bad));
    TArray<uint8> After;
    TestTrue(TEXT("Rejected load preserves state"), Left->SaveCheckpoint(After) && After == A);
    FEcoLandscapeInfo Info;
    TestTrue(TEXT("Day and terrain count"), Left->ReadInfo(Info) && Info.Day == 1 && Info.Cells == 1);
    Left->ResetLandscape();Right->ResetLandscape();
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEcoCoupledContinuation, "Eco.Coupled.NativeContinuation",
    EAutomationTestFlags::ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FEcoCoupledContinuation::RunTest(const FString& Parameters)
{
    (void)Parameters;
    TArray<uint8> Land, Saved, After, Other;
    if (!TestTrue(TEXT("Create initial landscape"), MakeFrame(Land))) return false;
    TStrongObjectPtr<UEcoCoupledComponent> A(NewObject<UEcoCoupledComponent>());
    TStrongObjectPtr<UEcoCoupledComponent> B(NewObject<UEcoCoupledComponent>());
    if (!TestTrue(TEXT("Create resident"), A->CreateFromLandscape(Land, 32) && A->SaveResident(Saved) && B->LoadResident(Saved))) return false;
    if (!TestTrue(TEXT("Advance coupled worlds"), A->AdvanceDay(1) && B->AdvanceDay(4))) return false;
    TestTrue(TEXT("Coupled replay equality"), A->SaveResident(After) && B->SaveResident(Other) && After == Other);
    TArray<FIntPoint> Positions{FIntPoint(0,0), FIntPoint(99,99)};
    TArray<FEcoCoupledCell> Cells;
    TestTrue(TEXT("Sparse read"), A->ReadCells(Positions, Cells) && Cells.Num()==2 && Cells[0].Present && !Cells[1].Present);
    A->ResetSimulation(); B->ResetSimulation();
    return true;
}
#endif
