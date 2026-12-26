// Asset lookup by name plus sound playback. Everything the level builder imports lives under /Game/Blackfern.
#pragma once
#include "CoreMinimal.h"
#include "UObject/UObjectGlobals.h"
class USoundBase;
class UAudioComponent;
class USceneComponent;
class UCameraComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;

namespace BFAssets
{
	template <typename T> T* Load(const TCHAR* Folder, const FString& Name)
	{
		const FString Path = FString::Printf(TEXT("/Game/Blackfern/%s/%s.%s"), Folder, *Name, *Name);
		return LoadObject<T>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	UStaticMesh* Mesh(const FString& Name);
	UMaterialInterface* Material(const FString& Name);
	/** Puts one of the body-camera shaders on a camera. Null if the material has not been built yet. */
	UMaterialInstanceDynamic* AddScreenEffect(UCameraComponent* Camera, const FString& Name);
	/** The lens shader bends the picture inwards, so the view must be wider. The centre keeps its size at any lens setting. */
	float LensFov(float Fov, float LensEffect);
	/** Sounds with variations are named S_Name_1..N; this picks one. */
	USoundBase* Sound(const FString& Name, int32 Variations = 0);
	void Play2D(const UObject* World, const FString& Name, float Volume = 1.f, float Pitch = 1.f, int32 Variations = 0);
	void PlayAt(const UObject* World, const FString& Name, const FVector& Where, float Volume = 1.f, float Pitch = 1.f, float Radius = 3000.f, int32 Variations = 0);
	UAudioComponent* Loop(USceneComponent* Parent, const FString& Name, float Volume, float Radius, bool bSpatial);
}
