#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "ArtBuilder.generated.h"

/** For Tools/import_art.py: turns the triangles of Art/models.json into a static mesh asset. Editor only. */
UCLASS()
class UArtBuilder : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Three corners per triangle, in order. Uv: place on the texture. Look: texture layer and grey shade per corner.
	 * Mask: per corner, how much of the side's colour it takes. Every face keeps its own flat normal.
	 */
	UFUNCTION(BlueprintCallable, Category = "Art")
	static bool BuildMesh(class UStaticMesh* Mesh, const TArray<FVector>& Corners, const TArray<FVector2D>& Uv, const TArray<FVector2D>& Look, const TArray<float>& Mask, class UMaterialInterface* Material);

	/** Empty assets for BuildBody. */
	UFUNCTION(BlueprintCallable, Category = "Art") static class USkeletalMesh* NewBody(const FString& Folder, const FString& Name);
	UFUNCTION(BlueprintCallable, Category = "Art") static class USkeleton* NewSkeleton(const FString& Folder, const FString& Name);

	/**
	 * A skinned mesh with its skeleton, both new and empty. Bones: parent index (-1 for the first) and place in the standing body, all unturned.
	 * Slots: material slot per triangle. BoneIds and Weights: three per corner.
	 */
	UFUNCTION(BlueprintCallable, Category = "Art")
	static bool BuildBody(class USkeletalMesh* Mesh, class USkeleton* Skeleton, const TArray<FName>& BoneNames, const TArray<int32>& Parents, const TArray<FVector>& Places,
		const TArray<FVector>& Corners, const TArray<FVector2D>& Uv, const TArray<FVector2D>& Look, const TArray<float>& Mask, const TArray<int32>& Slots, const TArray<FName>& SlotNames,
		const TArray<int32>& BoneIds, const TArray<float>& Weights, class UMaterialInterface* Material);
};
