#include "BFAssets.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "UObject/Package.h"

namespace BFAssets
{
	static USoundAttenuation* Attenuation(float Radius)
	{
		static TMap<int32, TWeakObjectPtr<USoundAttenuation>> Cache;
		const int32 Key = FMath::RoundToInt(Radius);
		if (USoundAttenuation* Hit = Cache.FindRef(Key).Get()) { return Hit; }
		USoundAttenuation* A = NewObject<USoundAttenuation>(GetTransientPackage());
		A->AddToRoot();
		A->Attenuation.bAttenuate = true;
		A->Attenuation.bSpatialize = true;
		A->Attenuation.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
		A->Attenuation.AttenuationShapeExtents = FVector(Radius * 0.06f, 0.f, 0.f);
		A->Attenuation.FalloffDistance = Radius;
		A->Attenuation.bAttenuateWithLPF = true;
		A->Attenuation.LPFRadiusMin = Radius * 0.15f;
		A->Attenuation.LPFRadiusMax = Radius;
		A->Attenuation.LPFFrequencyAtMax = 1800.f;
		Cache.Add(Key, A);
		return A;
	}
	UStaticMesh* Mesh(const FString& Name) { return Load<UStaticMesh>(TEXT("Meshes"), Name); }
	UMaterialInterface* Material(const FString& Name) { return Load<UMaterialInterface>(TEXT("Materials"), Name); }
	USoundBase* Sound(const FString& Name, int32 Variations)
	{
		return Load<USoundBase>(TEXT("Sounds"), Variations > 0 ? FString::Printf(TEXT("S_%s_%d"), *Name, FMath::RandRange(1, Variations)) : FString::Printf(TEXT("S_%s"), *Name));
	}
	void Play2D(const UObject* World, const FString& Name, float Volume, float Pitch, int32 Variations)
	{
		if (USoundBase* S = Sound(Name, Variations)) { UGameplayStatics::PlaySound2D(World, S, Volume, Pitch); }
	}
	void PlayAt(const UObject* World, const FString& Name, const FVector& Where, float Volume, float Pitch, float Radius, int32 Variations)
	{
		if (USoundBase* S = Sound(Name, Variations)) { UGameplayStatics::PlaySoundAtLocation(World, S, Where, FRotator::ZeroRotator, Volume, Pitch, 0.f, Attenuation(Radius)); }
	}
	UAudioComponent* Loop(USceneComponent* Parent, const FString& Name, float Volume, float Radius, bool bSpatial)
	{
		USoundBase* S = Sound(Name);
		if (!S || !Parent) { return nullptr; }
		UAudioComponent* C = UGameplayStatics::SpawnSoundAttached(S, Parent, NAME_None, FVector::ZeroVector, EAttachLocation::KeepRelativeOffset, false, Volume, 1.f, 0.f, bSpatial ? Attenuation(Radius) : nullptr);
		if (C && !bSpatial) { C->bAllowSpatialization = false; }
		return C;
	}

	UMaterialInstanceDynamic* AddScreenEffect(UCameraComponent* Camera, const FString& Name)
	{
		UMaterialInterface* M = Camera ? Material(Name) : nullptr;
		if (!M) { return nullptr; }
		UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(M, Camera);
		Camera->PostProcessSettings.AddBlendable(D, 1.f);
		return D;
	}

	float LensFov(float Fov, float LensEffect)
	{
		// Must match the bend in the LENS shader: strength 0.42, measured at the corner (1.04).
		constexpr float Bend = 0.42f * 1.04f;
		const float Half = FMath::DegreesToRadians(Fov * 0.5f);
		return FMath::RadiansToDegrees(2.f * FMath::Atan(FMath::Tan(Half) * (1.f + Bend * LensEffect) / (1.f + Bend)));
	}
}
