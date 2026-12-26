#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "BFBuildTools.generated.h"

/** Helpers for Content/Python/build_blackfern.py, which imports the game bit by bit. Outside the editor they do nothing. */
UCLASS()
class BLACKFERN_API UBFBuildTools : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** How many textures, meshes and shaders Unreal is still working on in the background. */
	UFUNCTION(BlueprintCallable, Category = "Blackfern")
	static int32 PendingWork();

	/** Frees everything that nothing uses any more. */
	UFUNCTION(BlueprintCallable, Category = "Blackfern")
	static void ReleaseMemory();
};
