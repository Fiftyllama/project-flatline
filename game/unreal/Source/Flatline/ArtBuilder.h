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
};
