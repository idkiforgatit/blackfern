#include "BFGameMode.h"
#include "BFAssets.h"
#include "BFCar.h"
#include "BFCharacter.h"
#include "BFForest.h"
#include "BFKing.h"
#include "BFPlayerController.h"
#include "BFProps.h"
#include "BFSettings.h"
#include "BFZombie.h"
#include "Blackfern.h"
#include "Components/DecalComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"

#define LOCTEXT_NAMESPACE "Blackfern"
using namespace BFCore;

ABFGameMode::ABFGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = ABFCharacter::StaticClass();
	PlayerControllerClass = ABFPlayerController::StaticClass();
}

void ABFGameMode::BeginPlay()
{
	Super::BeginPlay();
	Forest = ABFForest::Find(GetWorld());
	Rng = FRng(uint32(FMath::Rand()) + 1u);
	for (TActorIterator<ABFCar> It(GetWorld()); It; ++It) { Car = *It; break; }
	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It) { if (It->ActorHasTag(TEXT("Sun"))) { Sun = *It; break; } }
	StationPower(false);
	UBFSettings::Get()->Apply(GetWorld()); UBFSettings::Get()->ApplyQuality(GetWorld());
	if (UGameplayStatics::HasOption(OptionsString, TEXT("Play"))) { StartMission(); }
}

void ABFGameMode::StartMission()
{
	Mission.Start(); EndT = 0.f; Lines.Reset(); SpawnTimer = 4.f;
	if (ABFPlayerController* PC = Cast<ABFPlayerController>(UGameplayStatics::GetPlayerController(this, 0))) { PC->EnterMission(); }
	for (int32 i = 0; i < 9; ++i) { SpawnOne(true); }
	Lines.Add({LOCTEXT("Intro1", "Dispatch: Camera four, you're live. Team Three went dark at 01:52, last seen past the trail sign."), 6.5f});
	Lines.Add({LOCTEXT("Intro2", "Dispatch: Radios are dead up there. Find their body cameras, then use the relay under the mast."), 6.5f});
	Lines.Add({LOCTEXT("Intro3", "Dispatch: You won't hear from us again until it's running. Follow the marker tape."), 5.5f});
}

void ABFGameMode::Restart() { UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)), true, TEXT("Play")); }
void ABFGameMode::ReturnToMenu() { UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)), true); }

void ABFGameMode::Tick(float Dt)
{
	Super::Tick(Dt);
	Mission.Tick(Dt);
	CaptionLeft -= Dt;
	if (CaptionLeft <= 0.f && Lines.Num() > 0) { CaptionText = Lines[0].Text; CaptionLeft = Lines[0].Seconds; Lines.RemoveAt(0); if (CaptionText.ToString().Contains(TEXT(":"))) { BFAssets::Play2D(this, TEXT("RadioOpen"), 0.45f); } }
	if (Mission.Stage == EStage::Dead || Mission.Stage == EStage::Won) { EndT = FMath::Min(1.f, EndT + Dt / 3.2f); }
	const APawn* P = UGameplayStatics::GetPlayerPawn(this, 0);
	FlowTimer -= Dt;
	if (FlowTimer <= 0.f && P && Forest.IsValid()) { FlowTimer = 0.45f; Forest->UpdateFlow(P->GetActorLocation()); }
	AmbientTimer -= Dt;
	if (AmbientTimer <= 0.f && P)
	{
		AmbientTimer = Rng.Range(9.f, 26.f);
		static const TCHAR* Names[] = {TEXT("Branch"), TEXT("Owl"), TEXT("Creak"), TEXT("FarMoan")};
		const float A = Rng.Range(0.f, 2.f * UE_PI);
		BFAssets::PlayAt(this, Names[Rng.Index(GetThreat() > 0.3f ? 4 : 3)], P->GetActorLocation() + FVector(FMath::Cos(A), FMath::Sin(A), 0.15f) * Rng.Range(1800.f, 3800.f), 0.6f, Rng.Range(0.9f, 1.1f), 7000.f);
	}
	if (KingTimer > 0.f) { KingTimer -= Dt; if (KingTimer <= 0.f) { WakeKing(); } }
	// The drive in takes about 17 s, so it leaves then: the countdown and the headlights agree.
	if (Mission.Stage == EStage::WaitCar && Car && Mission.TimeLeft <= 17.f) { Car->Summon(); }
	if (Mission.Playing()) { DirectorTick(Dt); SpawnTick(Dt); }
	DawnTick(Dt);
}

void ABFGameMode::DawnTick(float Dt)
{
	Dawn.Tick(FDawn::Target(Mission, Car && Car->HasDriver(), Car ? Car->RoadLeft() : 0.f), Dt);
	if (Sun) { Sun->SetActorRotation(FRotator(-Dawn.Elevation, Sun->GetActorRotation().Yaw, 0.f)); }
}

void ABFGameMode::DirectorTick(float Dt)
{
	ABFCharacter* P = Cast<ABFCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!P) { return; }
	float Near = 200.f;
	for (const ABFZombie* Z : Zombies) { if (IsValid(Z) && Z->IsAlive() && Z->IsAwake()) { Near = FMath::Min(Near, float(FVector::Dist(Z->GetActorLocation(), P->GetActorLocation())) / 100.f); } }
	const float Shock = FMath::Max(0.f, LastHealth - P->GetHealth()) + float(Mission.Shots - LastShots) * 2.f; LastHealth = P->GetHealth(); LastShots = Mission.Shots;
	Director.Tick(Near, Shock, Dt, Rng);
	if (Mission.Stage < EStage::WaitCar && Director.TakeCue(Near, Rng))
	{
		// Something walks up behind you, stops when you would turn, and was never there.
		const float A = FMath::DegreesToRadians(float(P->GetActorRotation().Yaw) + 180.f + Rng.Range(-50.f, 50.f)); CueAt = P->GetActorLocation() + FVector(FMath::Cos(A), FMath::Sin(A), 0.f) * Rng.Range(700.f, 1200.f);
		if (Rng.Range(0.f, 1.f) < 0.7f) { CueSteps = 2 + Rng.Index(4); CueStep = 0.f; } else { P->FlickerTorch(Rng.Range(0.5f, 1.3f)); }
	}
	if (CueSteps > 0 && (CueStep -= Dt) <= 0.f)
	{
		--CueSteps; CueStep = Rng.Range(0.5f, 0.85f); CueAt += (P->GetActorLocation() - CueAt).GetSafeNormal2D() * 55.f;
		const bool bSnap = CueSteps == 0 && Rng.Range(0.f, 1.f) < 0.4f;
		BFAssets::PlayAt(this, bSnap ? TEXT("Branch") : TEXT("StepForest"), CueAt, 0.55f, Rng.Range(0.84f, 0.95f), 2600.f, bSnap ? 0 : 5);
	}
}

void ABFGameMode::SpawnTick(float Dt)
{
	Zombies.RemoveAll([](const TObjectPtr<ABFZombie>& Z) { return !IsValid(Z); });
	SpawnTimer -= Dt;
	if (SpawnTimer > 0.f) { return; }
	const APawn* P = UGameplayStatics::GetPlayerPawn(this, 0);
	int32 Alive = 0;
	for (ABFZombie* Z : Zombies)
	{
		if (!Z->IsAlive()) { continue; }
		// Quietly recycle wanderers that were left far behind.
		if (P && FVector::Dist(Z->GetActorLocation(), P->GetActorLocation()) > 7500.f && !Z->WasRecentlyRendered(2.f)) { Z->Destroy(); continue; }
		++Alive;
	}
	if (Mission.Stage < EStage::WaitCar && !Director.MaySpawn()) { SpawnTimer = 2.f; return; } // the quiet after a fight is real
	SpawnTimer = Mission.SpawnGap() * Rng.Range(0.75f, 1.3f);
	if (Alive < Mission.MaxAlive()) { SpawnOne(Mission.Stage < EStage::WaitCar); }
}

void ABFGameMode::SpawnOne(bool bAllowDormant)
{
	const APawn* P = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!P || !Forest.IsValid() || Forest->Spots().empty()) { return; }
	Forest->UpdateFlow(P->GetActorLocation());
	const FVector L = P->GetActorLocation(), F = P->GetActorForwardVector();
	const int32 I = PickSpawn(Forest->Spots(), Forest->Flow(), float(L.X), float(L.Y), float(F.X), float(F.Y), Rng, 1900.f, 5200.f);
	if (I < 0 || I == LastSpot) { return; }
	LastSpot = I;
	const bool bBog = Forest->Spots()[size_t(I)].bBog;
	FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	if (ABFZombie* Z = GetWorld()->SpawnActor<ABFZombie>(ABFZombie::StaticClass(), Forest->SpawnPoint(I) + FVector(0.f, 0.f, 96.f), FRotator(0.f, Rng.Range(0.f, 360.f), 0.f), SP))
	{
		Z->Setup(Rng.Index(3), bBog && bAllowDormant);
		Zombies.Add(Z);
		if (Mission.Stage >= EStage::WaitCar) { Z->Hear(L, 1.f, 20000.f); }
	}
}

void ABFGameMode::ReportNoise(const FVector& Where, float Loudness, float Radius)
{
	for (ABFZombie* Z : Zombies) { if (IsValid(Z)) { Z->Hear(Where, Loudness, Radius); } }
}

void ABFGameMode::FireBullet(ABFCharacter* Shooter, const FVector& From, const FVector& Dir)
{
	++Mission.Shots;
	FHitResult Hit; FCollisionQueryParams Q(SCENE_QUERY_STAT(BFBullet), true, Shooter);
	const FVector Start = Shooter->EyeLocation(); // start behind the muzzle, so a zombie in your face is still hit
	const float Back = FMath::Max(0.f, float((From - Start) | Dir)); const FVector O = From - Dir * Back; const float Range = 15000.f;
	const bool bWorld = GetWorld()->LineTraceSingleByChannel(Hit, From, From + Dir * Range, ECC_Visibility, Q);
	float Best = bWorld ? Hit.Distance + Back : Range; ABFZombie* Victim = nullptr; EZone Zone = EZone::Torso; FName Bone = NAME_None;
	for (ABFZombie* Z : Zombies)
	{
		if (!IsValid(Z)) { continue; }
		EZone ThisZone = EZone::Torso; FName ThisBone = NAME_None;
		const float T = Z->TraceBody(O, Dir, Best, ThisZone, ThisBone);
		if (T >= 0.f && T < Best) { Best = T; Victim = Z; Zone = ThisZone; Bone = ThisBone; }
	}
	if (IsValid(King)) { const float T = King->TraceBody(O, Dir, Best); if (T >= 0.f && T < Best) { ++Mission.Hits; King->TakeBullet(O + Dir * T); ABFPuff::Spawn(GetWorld(), O + Dir * T, -Dir * 40.f, EBFPuff::Blood); return; } }
	const FVector End = O + Dir * Best;
	ABFPuff::Spawn(GetWorld(), From + Dir * 6.f, Dir * 60.f + FVector(0.f, 0.f, 18.f), EBFPuff::Smoke);
	if (Victim)
	{
		++Mission.Hits;
		ABFPuff::Spawn(GetWorld(), End, -Dir * 40.f + FVector(0.f, 0.f, 30.f), EBFPuff::Blood); ABFPuff::Spawn(GetWorld(), End + Dir * 24.f, Dir * 170.f, EBFPuff::Blood);
		Victim->TakeBullet(End, Dir, Zone, Bone);
		// spatter on whatever stands behind
		FHitResult Behind; FCollisionQueryParams QB(SCENE_QUERY_STAT(BFSplat), true, Shooter);
		if (GetWorld()->LineTraceSingleByChannel(Behind, End, End + (Dir + FVector(0.f, 0.f, -0.25f)) * 320.f, ECC_Visibility, QB)) { if (UMaterialInterface* M = BFAssets::Material(TEXT("M_BloodDecal"))) { UGameplayStatics::SpawnDecalAtLocation(this, M, FVector(12.f, Rng.Range(16.f, 38.f), Rng.Range(16.f, 38.f)), Behind.ImpactPoint, (-Behind.ImpactNormal).Rotation() + FRotator(0.f, 0.f, Rng.Range(0.f, 360.f)), 90.f); } }
	}
	else if (bWorld)
	{
		const bool bWood = Hit.GetActor() && (Hit.GetActor()->ActorHasTag(TEXT("Wood")) || Hit.GetActor()->IsA<ABFForest>());
		ABFPuff::Spawn(GetWorld(), End + Hit.ImpactNormal * 3.f, Hit.ImpactNormal * 120.f + FVector(0.f, 0.f, 40.f), EBFPuff::Dust);
		BFAssets::PlayAt(this, bWood ? TEXT("ImpactWood") : TEXT("ImpactSoil"), End, 0.8f, Rng.Range(0.9f, 1.1f), 3500.f);
		if (bWood) { if (UMaterialInterface* M = BFAssets::Material(TEXT("M_BulletDecal"))) { UGameplayStatics::SpawnDecalAtLocation(this, M, FVector(5.f, 2.6f, 2.6f), Hit.ImpactPoint, (-Hit.ImpactNormal).Rotation(), 60.f); } }
	}
}

void ABFGameMode::EjectCasing(const FVector& Where, const FVector& Velocity) { ABFCasing::Spawn(GetWorld(), Where, Velocity); }

void ABFGameMode::QueueLog(int32 Index)
{
	Lines.Reset(); CaptionLeft = 0.f;
	switch (Index)
	{
	case 0:
		Lines.Add({LOCTEXT("Log0a", "[CAM 01 / 01:31] Haddow: Found the hikers' tent. Bags are packed. Boots still outside."), 6.f});
		Lines.Add({LOCTEXT("Log0b", "[CAM 01 / 01:38] Haddow: Ground's moving. No, listen. Under the tent. It's breathing."), 6.f});
		break;
	case 1:
		Lines.Add({LOCTEXT("Log1a", "[CAM 02 / 01:44] Okoro: That's a hand. Peat keeps them whole. This one could be two thousand years old."), 6.5f});
		Lines.Add({LOCTEXT("Log1b", "[CAM 02 / 01:46] Okoro: It wasn't pointing this way before."), 5.f});
		break;
	default:
		Lines.Add({LOCTEXT("Log2a", "[CAM 03 / 01:50] Lindqvist: I'm in the hut. Haddow's outside. He keeps knocking."), 6.f});
		Lines.Add({LOCTEXT("Log2b", "[CAM 03 / 01:52] Lindqvist: I watched the bog take him an hour ago."), 5.5f});
		break;
	}
}

bool ABFGameMode::RecorderFound(int32 Index)
{
	if (!Mission.FindRecorder(Index)) { return false; }
	BFAssets::Play2D(this, TEXT("RecorderPlay"), 0.8f);
	QueueLog(Index);
	if (Mission.Stage == EStage::StartRelay) { Lines.Add({LOCTEXT("AllFound", "That's all three. The mast is on the ridge. Get to the relay."), 5.f}); }
	SpawnTimer = FMath::Min(SpawnTimer, 5.f);
	return true;
}

bool ABFGameMode::RelayStarted()
{
	if (!Mission.StartRelay()) { return false; }
	StationPower(true);
	Lines.Reset(); CaptionLeft = 0.f;
	Lines.Add({LOCTEXT("Relay1", "Dispatch: Camera four, we're receiving. We can see... what is that behind you? Don't answer. Move."), 6.5f});
	Lines.Add({LOCTEXT("Relay2", "Dispatch: Power's back at the ranger station, south-east. Look for the lights. Boot the terminal. It can bring the recovery car to you."), 5.5f});
	if (const APawn* P = UGameplayStatics::GetPlayerPawn(this, 0)) { ReportNoise(P->GetActorLocation(), 1.f, 30000.f); }
	SpawnTimer = 3.f;
	return true;
}

void ABFGameMode::StationPower(bool bOn)
{
	for (TActorIterator<AActor> It(GetWorld()); It; ++It) { if (It->ActorHasTag(TEXT("StationPower"))) { It->SetActorHiddenInGame(!bOn); } }
}

bool ABFGameMode::CarCalled()
{
	if (!Mission.CallCar()) { return false; }
	Lines.Reset(); CaptionLeft = 0.f;
	Lines.Add({LOCTEXT("Car1", "Dispatch: Recovery unit is rolling. No driver, it knows the road. Stay by the station."), 5.5f});
	Lines.Add({LOCTEXT("Car2", "Dispatch: Camera four... the whole bog just stood up."), 5.f});
	KingTimer = 13.f; SpawnTimer = 4.f;
	if (!Car) { UE_LOG(LogBlackfern, Error, TEXT("There is no recovery car in this level. Rebuild it with Tools > Build Blackfern.")); }
	return true;
}

void ABFGameMode::WakeKing()
{
	APawn* P = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!P || King) { return; }
	// He always comes from somewhere you can hear before you can see.
	const FVector Bog(3000.f, -600.f, 0.f); const FVector Dir = (Bog - P->GetActorLocation()).GetSafeNormal2D();
	FVector Where = P->GetActorLocation() + Dir * 5200.f;
	FHitResult Hit; if (GetWorld()->LineTraceSingleByChannel(Hit, Where + FVector(0.f, 0.f, 3000.f), Where - FVector(0.f, 0.f, 3000.f), ECC_Visibility)) { Where = Hit.ImpactPoint; }
	FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	King = GetWorld()->SpawnActor<ABFKing>(ABFKing::StaticClass(), Where, (-Dir).Rotation(), SP);
	Say(LOCTEXT("King", "Dispatch: That one isn't on any list we have. Don't fight it. Get to the car."), 5.5f);
}

void ABFGameMode::CarArrived()
{
	if (Mission.CarArrived()) { Say(LOCTEXT("CarHere", "That's the car. Go."), 3.f); if (Car) { Car->Honk(); } }
}

void ABFGameMode::EnterCar(ABFCharacter* Driver)
{
	if (!Car || !Driver || Mission.Stage != EStage::Extract) { return; }
	Car->Board(Driver);
	Lines.Reset(); CaptionLeft = 0.f;
	Lines.Add({LOCTEXT("Drive1", "Dispatch: Follow the road west and round to the north barrier. It's getting light. Do not slow down."), 5.5f});
}

void ABFGameMode::GateBroken()
{
	if (!Mission.BreakGate()) { return; }
	for (TActorIterator<AActor> It(GetWorld()); It; ++It) { if (It->ActorHasTag(TEXT("Gate"))) { It->SetActorHiddenInGame(true); It->SetActorEnableCollision(false); } }
	Lines.Reset(); CaptionLeft = 0.f;
	Lines.Add({LOCTEXT("Out1", "Dispatch: You're through. Keep going, camera four. Up onto the moor."), 5.f});
	Lines.Add({LOCTEXT("Out2", "Dispatch: He's stopped at the trees. He won't come out into the light."), 6.f});
}

void ABFGameMode::Extracted()
{
	if (!Mission.ReachExtraction()) { return; }
	Lines.Reset(); CaptionLeft = 0.f; BFAssets::Play2D(this, TEXT("Extract"), 0.9f);
	if (ABFPlayerController* PC = Cast<ABFPlayerController>(UGameplayStatics::GetPlayerController(this, 0))) { PC->EndMission(true); }
}

void ABFGameMode::PlayerDied()
{
	Mission.Kill(); Lines.Reset(); CaptionLeft = 0.f;
	if (ABFPlayerController* PC = Cast<ABFPlayerController>(UGameplayStatics::GetPlayerController(this, 0))) { PC->EndMission(false); }
}

void ABFGameMode::ZombieDied(ABFZombie*) { ++Mission.Kills; }
void ABFGameMode::Say(const FText& Line, float Seconds) { Lines.Insert({Line, Seconds}, 0); CaptionLeft = 0.f; }

FText ABFGameMode::Objective() const
{
	switch (Mission.Stage)
	{
	case EStage::FindRecorders: return FText::Format(LOCTEXT("Obj1", "Find Team Three's body cameras  {0}/3"), Mission.FoundCount());
	case EStage::StartRelay: return LOCTEXT("Obj2", "Reach the relay under the ridge mast");
	case EStage::BootComputer: return LOCTEXT("ObjPc", "Boot the terminal in the ranger station, south-east of the bog");
	case EStage::WaitCar: return FText::Format(LOCTEXT("ObjWait", "Hold the station. Recovery car in {0} s"), FMath::CeilToInt(Mission.TimeLeft));
	case EStage::Extract: return Car && Car->HasDriver() ? (Mission.bGate ? LOCTEXT("ObjMoor", "Drive into the light") : LOCTEXT("ObjDrive", "Outrun him. Break through the north barrier")) : LOCTEXT("ObjCar", "Get in the car");
	default: return FText::GetEmpty();
	}
}
#undef LOCTEXT_NAMESPACE
