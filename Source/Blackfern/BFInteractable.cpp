#include "BFInteractable.h"
#include "BFAssets.h"
#include "BFCharacter.h"
#include "BFGameMode.h"
#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"

#define LOCTEXT_NAMESPACE "Blackfern"

ABFInteractable::ABFInteractable()
{
	PrimaryActorTick.bCanEverTick = true;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	RootComponent = Mesh;
	Mesh->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Mesh);
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(0.f); Light->SetAttenuationRadius(220.f); Light->SetCastShadows(false); Light->SetRelativeLocation(FVector(0.f, 3.f, 11.f));
}

void ABFInteractable::BeginPlay() { Super::BeginPlay(); Clock = FMath::FRandRange(0.f, 5.f); }

FVector ABFInteractable::FocusPoint() const { return Item == EBFItem::Relay ? GetActorLocation() + FVector(0.f, 0.f, 105.f) : Mesh->GetBounds().Origin; }

void ABFInteractable::Tick(float Dt)
{
	Super::Tick(Dt);
	Clock += Dt;
	const ABFGameMode* G = GetWorld()->GetAuthGameMode<ABFGameMode>();
	if (Item == EBFItem::Recorder && !bTaken)
	{
		// The status LED still blinks, and the low-battery beep carries. Both help you find it in the dark.
		const bool bOn = FMath::Frac(Clock / 1.6f) < 0.09f;
		Light->SetLightColor(FLinearColor(1.f, 0.04f, 0.02f)); Light->SetIntensity(bOn ? 1.6f : 0.f);
		BeepTimer -= Dt;
		if (BeepTimer <= 0.f) { BeepTimer = 4.8f; BFAssets::PlayAt(this, TEXT("RecorderBeep"), GetActorLocation(), 0.8f, 1.f, 3200.f); }
	}
	if (Item == EBFItem::Relay && G)
	{
		const BFCore::EStage S = G->GetMission().Stage;
		const bool bLive = S > BFCore::EStage::StartRelay && S <= BFCore::EStage::Won;
		Light->SetRelativeLocation(FVector(0.f, -60.f, 150.f)); Light->SetAttenuationRadius(700.f);
		Light->SetLightColor(bLive ? FLinearColor(0.15f, 1.f, 0.35f) : FLinearColor(1.f, 0.35f, 0.05f)); Light->SetIntensity(bLive ? 6.f : (FMath::Frac(Clock) < 0.5f ? 3.f : 0.2f));
	}
}

bool ABFInteractable::CanUse() const
{
	if (bTaken) { return false; }
	const ABFGameMode* G = GetWorld()->GetAuthGameMode<ABFGameMode>();
	if (!G || !G->GetMission().Playing()) { return false; }
	switch (Item)
	{
	case EBFItem::Relay: return G->GetMission().Stage <= BFCore::EStage::StartRelay;
	case EBFItem::Extraction: return false; // the car reaches the barrier by itself: see ABFCar
	case EBFItem::Computer: return true;
	case EBFItem::Car: return G->GetMission().Stage == BFCore::EStage::Extract;
	default: return true;
	}
}

FText ABFInteractable::Prompt() const
{
	const ABFGameMode* G = GetWorld() ? GetWorld()->GetAuthGameMode<ABFGameMode>() : nullptr;
	switch (Item)
	{
	case EBFItem::Recorder: return LOCTEXT("UseRecorder", "Take the body camera");
	case EBFItem::Ammo: return LOCTEXT("UseAmmo", "Take ammunition");
	case EBFItem::Medkit: return LOCTEXT("UseMedkit", "Dress your wounds");
	case EBFItem::Relay: return G && G->GetMission().Stage == BFCore::EStage::StartRelay ? LOCTEXT("UseRelay", "Hold to send the footage and restore power") : LOCTEXT("RelayLocked", "Relay offline. Bring all three cameras");
	case EBFItem::Extraction: return LOCTEXT("UseExtract", "Leave the forest");
	case EBFItem::Car: return LOCTEXT("UseCar", "Get in and drive");
	default: break;
	}
	return FText::GetEmpty();
}

void ABFInteractable::Use(ABFCharacter* By)
{
	ABFGameMode* G = GetWorld()->GetAuthGameMode<ABFGameMode>();
	if (!G || !By || !CanUse()) { return; }
	bool bConsume = false;
	switch (Item)
	{
	case EBFItem::Recorder: bConsume = G->RecorderFound(Index); break;
	case EBFItem::Ammo: bConsume = By->GiveAmmo(BFCore::FPistol::PerCase); if (bConsume) { BFAssets::Play2D(this, TEXT("PickupAmmo"), 0.8f); } else { G->Say(LOCTEXT("AmmoFull", "I can't carry any more."), 2.5f); } break;
	case EBFItem::Medkit: bConsume = By->GiveHealth(60.f); if (bConsume) { BFAssets::Play2D(this, TEXT("Bandage"), 0.8f); } else { G->Say(LOCTEXT("NotHurt", "Not hurt. Save it."), 2.5f); } break;
	case EBFItem::Relay:
		if (G->RelayStarted()) { BFAssets::PlayAt(this, TEXT("RelayStart"), GetActorLocation(), 1.f, 1.f, 6000.f); Hum = BFAssets::Loop(Mesh, TEXT("GeneratorLoop"), 0.8f, 4500.f, true); }
		else { BFAssets::PlayAt(this, TEXT("RelayDeny"), GetActorLocation(), 0.8f, 1.f, 1500.f); }
		break;
	case EBFItem::Car: G->EnterCar(By); break;
	default: break;
	}
	if (bConsume)
	{
		bTaken = true;
		SetActorHiddenInGame(true); SetActorEnableCollision(false); SetActorTickEnabled(false); Light->SetVisibility(false);
	}
}
#undef LOCTEXT_NAMESPACE
