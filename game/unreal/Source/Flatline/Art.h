#pragma once

#include "CoreMinimal.h"

class UStaticMesh;
class UStaticMeshComponent;
class USceneComponent;

/** The retro look: models from /Game/Art, made by Tools/make-art.bat. Only looks; hits and collision stay with the plain boxes. */
namespace Flatline::Art
{
	UStaticMesh* Mesh(const TCHAR* Name);
	/** Cloth and paint of a side. */
	FLinearColor Uniform(uint8 Side);
	/** Adds a model that nothing collides with. */
	UStaticMeshComponent* Add(AActor& Owner, USceneComponent* Parent, const TCHAR* Name, const FTransform& Place = FTransform::Identity, const FLinearColor& Tint = FLinearColor::White);
	/** Tint: the side's colour. State: laid over everything, by its alpha. */
	void Paint(UStaticMeshComponent& Part, const FLinearColor& Tint, const FLinearColor& State = FLinearColor(0, 0, 0, 0));
	/** Keeps a box as what bullets and people hit, but shows a model instead. */
	void Dress(UStaticMeshComponent& Box, const TCHAR* Name, const FTransform& Place = FTransform::Identity, const FLinearColor& Tint = FLinearColor::White);

	/** The middle joint of a two-part limb, bending towards Pole. End is pulled in if it is out of reach. */
	FVector Bend(const FVector& Start, FVector& End, double Upper, double Lower, const FVector& Pole);
	/** A limb piece hangs down from its joint: turns it to point from A to B. */
	FQuat Along(const FVector& A, const FVector& B, const FVector& Front);
}
