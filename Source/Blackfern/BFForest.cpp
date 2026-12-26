#include "BFForest.h"
#include "Blackfern.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"

ABFForest::ABFForest()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Static);
}

int32 ABFForest::AddLayer(FName LayerName, UStaticMesh* Mesh, const TArray<FTransform>& Transforms, bool bCollide, bool bVisible, bool bCastShadow, float CullDistance)
{
	if (!Mesh || Transforms.Num() == 0) { return 0; }
	Modify();
	UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this, MakeUniqueObjectName(this, UInstancedStaticMeshComponent::StaticClass(), LayerName), RF_Transactional);
	C->SetMobility(EComponentMobility::Static);
	C->SetStaticMesh(Mesh);
	C->SetupAttachment(RootComponent);
	C->SetCollisionProfileName(bCollide ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
	C->SetCastShadow(bCastShadow);
	C->SetHiddenInGame(!bVisible);
	C->SetVisibility(bVisible);
	C->bAffectDistanceFieldLighting = bCastShadow;
	if (CullDistance > 0.f) { C->SetCullDistances(FMath::RoundToInt(CullDistance * 0.75f), FMath::RoundToInt(CullDistance)); }
	AddInstanceComponent(C);
	C->RegisterComponent();
	C->AddInstances(Transforms, false, true, false);
	CoverLayers.Add(C);
	LayerCull.Add(CullDistance);
	return C->GetInstanceCount();
}

void ABFForest::ClearLayers()
{
	Modify();
	for (UInstancedStaticMeshComponent* C : CoverLayers)
	{
		if (C) { RemoveInstanceComponent(C); C->DestroyComponent(); }
	}
	CoverLayers.Reset();
	LayerCull.Reset();
}

void ABFForest::SetNavigation(int32 Width, int32 Height, float CellSize, FVector2D Origin, const TArray<uint8>& Cost)
{
	Modify();
	NavW = Width; NavH = Height; NavCell = CellSize; NavOrigin = Origin; NavCost = Cost;
}

void ABFForest::SetSpawns(const TArray<FVector>& Points, const TArray<bool>& Bog)
{
	Modify();
	SpawnPoints = Points; SpawnBog = Bog;
}

void ABFForest::BeginPlay()
{
	Super::BeginPlay();
	if (NavW > 0 && NavCost.Num() == NavW * NavH)
	{
		Field.Init(NavW, NavH, NavCell, float(NavOrigin.X), float(NavOrigin.Y));
		for (int32 Y = 0; Y < NavH; ++Y) { for (int32 X = 0; X < NavW; ++X) { Field.SetCost(X, Y, NavCost[Y * NavW + X]); } }
	}
	else
	{
		UE_LOG(LogBlackfern, Error, TEXT("The forest has no navigation grid. Rebuild the level with Content/Python/build_blackfern.py."));
	}
	SpawnCache.clear();
	for (int32 i = 0; i < SpawnPoints.Num(); ++i) { SpawnCache.push_back({float(SpawnPoints[i].X), float(SpawnPoints[i].Y), SpawnBog.IsValidIndex(i) && SpawnBog[i]}); }
}

ABFForest* ABFForest::Find(const UWorld* World)
{
	for (TActorIterator<ABFForest> It(World); It; ++It) { return *It; }
	return nullptr;
}

void ABFForest::UpdateFlow(const FVector& Goal) { if (Field.W > 0) { Field.Build(float(Goal.X), float(Goal.Y)); } }

bool ABFForest::FlowDirection(const FVector& From, FVector& OutDir) const
{
	float DX = 0.f, DY = 0.f;
	if (Field.W == 0 || !Field.Dir(float(From.X), float(From.Y), DX, DY)) { return false; }
	OutDir = FVector(DX, DY, 0.f);
	return true;
}

bool ABFForest::IsBlocked(const FVector& Where) const
{
	int CX = 0, CY = 0;
	Field.ToCell(float(Where.X), float(Where.Y), CX, CY);
	return Field.Blocked(CX, CY);
}

bool ABFForest::IsWet(const FVector& Where) const
{
	int CX = 0, CY = 0;
	Field.ToCell(float(Where.X), float(Where.Y), CX, CY);
	return Field.In(CX, CY) && Field.Cost[Field.Id(CX, CY)] >= 3;
}

void ABFForest::SetGroundCoverDistance(float Scale)
{
	for (int32 i = 0; i < CoverLayers.Num(); ++i)
	{
		if (CoverLayers[i] && LayerCull.IsValidIndex(i) && LayerCull[i] > 0.f) { CoverLayers[i]->SetCullDistances(FMath::RoundToInt(LayerCull[i] * 0.75f * Scale), FMath::RoundToInt(LayerCull[i] * Scale)); }
	}
}
