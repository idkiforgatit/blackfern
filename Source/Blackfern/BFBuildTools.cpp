#include "BFBuildTools.h"
#include "UObject/UObjectGlobals.h"
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#endif

int32 UBFBuildTools::PendingWork()
{
#if WITH_EDITOR
	return FAssetCompilingManager::Get().GetNumRemainingAssets();
#else
	return 0;
#endif
}

void UBFBuildTools::ReleaseMemory()
{
#if WITH_EDITOR
	CollectGarbage(RF_Standalone);
#endif
}
