#include "BFSettings.h"
#include "AudioDevice.h"
#include "BFForest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/GameUserSettings.h"
#include "Kismet/GameplayStatics.h"

static const TCHAR* BFSlot = TEXT("BlackfernOptions");

UBFSettings* UBFSettings::Get()
{
	static TWeakObjectPtr<UBFSettings> Cached;
	if (Cached.IsValid()) { return Cached.Get(); }
	UBFSettings* S = nullptr;
	if (UGameplayStatics::DoesSaveGameExist(BFSlot, 0)) { S = Cast<UBFSettings>(UGameplayStatics::LoadGameFromSlot(BFSlot, 0)); }
	if (!S) { S = Cast<UBFSettings>(UGameplayStatics::CreateSaveGameObject(UBFSettings::StaticClass())); }
	S->AddToRoot();
	Cached = S;
	return S;
}

void UBFSettings::Store() { UGameplayStatics::SaveGameToSlot(this, BFSlot, 0); }

void UBFSettings::Apply(UWorld* World)
{
	if (!World) { return; }
	if (FAudioDeviceHandle Device = World->GetAudioDevice()) { Device->SetTransientPrimaryVolume(FMath::Clamp(Volume, 0.f, 1.f)); }
}

void UBFSettings::ApplyQuality(UWorld* World)
{
	const int32 Q = FMath::Clamp(Quality, 0, 3);
	if (UGameUserSettings* G = GEngine ? GEngine->GetGameUserSettings() : nullptr) { G->SetOverallScalabilityLevel(Q); G->ApplyNonResolutionSettings(); G->SaveSettings(); }
	if (ABFForest* F = World ? ABFForest::Find(World) : nullptr) { static const float Scale[] = {0.55f, 0.75f, 1.f, 1.35f}; F->SetGroundCoverDistance(Scale[Q]); }
}
