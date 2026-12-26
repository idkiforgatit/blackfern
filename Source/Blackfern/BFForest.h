// The map: instanced vegetation, invisible trunk colliders, and the baked navigation grid the zombies share.
#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BFCore.h"
#include "BFForest.generated.h"

class UStaticMesh;
class UInstancedStaticMeshComponent;

UCLASS()
class BLACKFERN_API ABFForest : public AActor
{
	GENERATED_BODY()
public:
	ABFForest();
	virtual void BeginPlay() override;

	/** Used by the level builder (Python). Returns the number of instances in the layer. */
	UFUNCTION(BlueprintCallable, Category = "Blackfern")
	int32 AddLayer(FName LayerName, UStaticMesh* Mesh, const TArray<FTransform>& Transforms, bool bCollide, bool bVisible, bool bCastShadow, float CullDistance);
	UFUNCTION(BlueprintCallable, Category = "Blackfern")
	void ClearLayers();
	UFUNCTION(BlueprintCallable, Category = "Blackfern")
	void SetNavigation(int32 Width, int32 Height, float CellSize, FVector2D Origin, const TArray<uint8>& Cost);
	UFUNCTION(BlueprintCallable, Category = "Blackfern")
	void SetSpawns(const TArray<FVector>& Points, const TArray<bool>& Bog);

	static ABFForest* Find(const UWorld* World);
	void UpdateFlow(const FVector& Goal);
	bool FlowDirection(const FVector& From, FVector& OutDir) const;
	bool IsBlocked(const FVector& Where) const;
	bool IsWet(const FVector& Where) const;
	const BFCore::FFlowField& Flow() const { return Field; }
	const std::vector<BFCore::FSpawnSpot>& Spots() const { return SpawnCache; }
	FVector SpawnPoint(int32 Index) const { return SpawnPoints.IsValidIndex(Index) ? SpawnPoints[Index] : FVector::ZeroVector; }
	/** Lets a wounded or scared run scale: grass density follows the quality setting. */
	void SetGroundCoverDistance(float Scale);

private:
	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> CoverLayers;
	UPROPERTY() TArray<float> LayerCull;
	UPROPERTY() int32 NavW = 0;
	UPROPERTY() int32 NavH = 0;
	UPROPERTY() float NavCell = 150.f;
	UPROPERTY() FVector2D NavOrigin = FVector2D::ZeroVector;
	UPROPERTY() TArray<uint8> NavCost;
	UPROPERTY() TArray<FVector> SpawnPoints;
	UPROPERTY() TArray<bool> SpawnBog;
	BFCore::FFlowField Field;
	std::vector<BFCore::FSpawnSpot> SpawnCache;
};
