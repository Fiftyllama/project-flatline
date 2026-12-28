#include "Art.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"

UStaticMesh* Flatline::Art::Mesh(const TCHAR* Name)
{
	return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Art/Models/SM_%s.SM_%s"), Name, Name));
}

FLinearColor Flatline::Art::Uniform(uint8 Side)
{
	return Side == 1 ? FLinearColor(0.20f, 0.30f, 0.40f) : Side == 2 ? FLinearColor(0.52f, 0.33f, 0.15f) : FLinearColor(0.34f, 0.35f, 0.22f);
}

UStaticMeshComponent* Flatline::Art::Add(AActor& Owner, USceneComponent* Parent, const TCHAR* Name, const FTransform& Place, const FLinearColor& Tint)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(&Owner);
	Part->SetStaticMesh(Mesh(Name));
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetCanEverAffectNavigation(false);
	Part->SetupAttachment(Parent);
	Part->SetRelativeTransform(Place);
	Part->RegisterComponent();
	if (Tint != FLinearColor::White)
	{
		Paint(*Part, Tint);
	}
	return Part;
}

void Flatline::Art::Paint(UStaticMeshComponent& Part, const FLinearColor& Tint, const FLinearColor& State)
{
	UMaterialInstanceDynamic* Material = Cast<UMaterialInstanceDynamic>(Part.GetMaterial(0));
	Material = Material ? Material : Part.CreateDynamicMaterialInstance(0);
	if (Material)
	{
		Material->SetVectorParameterValue(TEXT("Tint"), Tint);
		Material->SetVectorParameterValue(TEXT("State"), State);
	}
}

void Flatline::Art::Dress(UStaticMeshComponent& Box, const TCHAR* Name, const FTransform& Place, const FLinearColor& Tint)
{
	if (Box.GetNetMode() != NM_DedicatedServer)
	{
		Box.SetHiddenInGame(true, false);
		Add(*Box.GetOwner(), Box.GetAttachParent(), Name, Place, Tint);
	}
}

FVector Flatline::Art::Bend(const FVector& Start, FVector& End, double Upper, double Lower, const FVector& Pole)
{
	const FVector Way = (End - Start).GetSafeNormal(UE_SMALL_NUMBER, -FVector::UpVector);
	const double Reach = FMath::Clamp(FVector::Dist(Start, End), FMath::Abs(Upper - Lower) + 0.5, Upper + Lower - 0.2);
	End = Start + Way * Reach;
	const double Ahead = (Upper * Upper - Lower * Lower + Reach * Reach) / (2 * Reach);
	const double Aside = FMath::Sqrt(FMath::Max(0.0, Upper * Upper - Ahead * Ahead));
	return Start + Way * Ahead + (Pole - Way * FVector::DotProduct(Pole, Way)).GetSafeNormal() * Aside;
}

FQuat Flatline::Art::Along(const FVector& A, const FVector& B, const FVector& Front)
{
	return FRotationMatrix::MakeFromZX((A - B).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector), Front).ToQuat();
}
