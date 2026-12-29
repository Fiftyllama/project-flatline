#include "ArtBuilder.h"

#include "Animation/Skeleton.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "MeshDescription.h"
#include "ReferenceSkeleton.h"
#include "SkeletalMeshAttributes.h"
#include "StaticMeshAttributes.h"
#if WITH_EDITOR
#include "StaticToSkeletalMeshConverter.h"
#endif

bool UArtBuilder::BuildMesh(UStaticMesh* Mesh, const TArray<FVector>& Corners, const TArray<FVector2D>& Uv, const TArray<FVector2D>& Look, const TArray<float>& Mask, UMaterialInterface* Material)
{
#if WITH_EDITOR
	const int32 Count = Corners.Num();
	if (!Mesh || Count == 0 || Count % 3 || Uv.Num() != Count || Look.Num() != Count || Mask.Num() != Count)
	{
		return false;
	}
	FMeshDescription Description;
	FStaticMeshAttributes Attributes(Description);
	Attributes.Register();
	TVertexAttributesRef<FVector3f> Positions = Attributes.GetVertexPositions();
	TVertexInstanceAttributesRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
	TVertexInstanceAttributesRef<FVector2f> Uvs = Attributes.GetVertexInstanceUVs();
	Uvs.SetNumChannels(3);
	const FPolygonGroupID Group = Description.CreatePolygonGroup();
	Attributes.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("Retro");
	for (int32 i = 0; i < Count; i += 3)
	{
		const FVector3f Normal = FVector3f(FVector::CrossProduct(Corners[i + 1] - Corners[i], Corners[i + 2] - Corners[i]).GetSafeNormal());
		TArray<FVertexInstanceID> Ids;
		for (const int32 k : { i, i + 2, i + 1 }) // Unreal's front faces wind the other way
		{
			const FVertexID Vertex = Description.CreateVertex();
			Positions[Vertex] = FVector3f(Corners[k]);
			const FVertexInstanceID Id = Description.CreateVertexInstance(Vertex);
			Normals[Id] = Normal;
			Uvs.Set(Id, 0, FVector2f(Uv[k]));
			Uvs.Set(Id, 1, FVector2f(Look[k]));
			Uvs.Set(Id, 2, FVector2f(Mask[k], 0));
			Ids.Add(Id);
		}
		Description.CreatePolygon(Group, Ids);
	}
	Mesh->Modify();
	Mesh->GetStaticMaterials() = { FStaticMaterial(Material, TEXT("Retro"), TEXT("Retro")) };
	Mesh->SetNumSourceModels(1);
	FMeshBuildSettings& Settings = Mesh->GetSourceModel(0).BuildSettings;
	Settings.bRecomputeNormals = false;
	Settings.bRecomputeTangents = true;
	Settings.bGenerateLightmapUVs = false;
	Settings.bUseFullPrecisionUVs = true;
	Settings.bRemoveDegenerates = true;
	Mesh->CreateMeshDescription(0, MoveTemp(Description));
	Mesh->CommitMeshDescription(0);
	Mesh->Build(true);
	Mesh->PostEditChange();
	Mesh->MarkPackageDirty();
	return true;
#else
	return false;
#endif
}

USkeletalMesh* UArtBuilder::NewBody(const FString& Folder, const FString& Name)
{
	return NewObject<USkeletalMesh>(CreatePackage(*(Folder / Name)), *Name, RF_Public | RF_Standalone);
}

USkeleton* UArtBuilder::NewSkeleton(const FString& Folder, const FString& Name)
{
	return NewObject<USkeleton>(CreatePackage(*(Folder / Name)), *Name, RF_Public | RF_Standalone);
}

bool UArtBuilder::BuildBody(USkeletalMesh* Mesh, USkeleton* Skeleton, const TArray<FName>& BoneNames, const TArray<int32>& Parents, const TArray<FVector>& Places,
	const TArray<FVector>& Corners, const TArray<FVector2D>& Uv, const TArray<FVector2D>& Look, const TArray<float>& Mask, const TArray<int32>& Slots, const TArray<FName>& SlotNames,
	const TArray<int32>& BoneIds, const TArray<float>& Weights, UMaterialInterface* Material)
{
#if WITH_EDITOR
	const int32 Count = Corners.Num();
	if (!Mesh || !Skeleton || Count == 0 || Count % 3 || Uv.Num() != Count || Look.Num() != Count || Mask.Num() != Count || Slots.Num() * 3 != Count
		|| BoneIds.Num() != Count * 3 || Weights.Num() != Count * 3 || Parents.Num() != BoneNames.Num() || Places.Num() != BoneNames.Num())
	{
		return false;
	}
	FReferenceSkeleton Bones;
	{
		FReferenceSkeletonModifier Modifier(Bones, nullptr);
		for (int32 i = 0; i < BoneNames.Num(); ++i)
		{
			const FVector From = Parents[i] == INDEX_NONE ? FVector::ZeroVector : Places[Parents[i]];
			Modifier.Add(FMeshBoneInfo(BoneNames[i], BoneNames[i].ToString(), Parents[i]), FTransform(Places[i] - From));
		}
	}

	FMeshDescription Description;
	FSkeletalMeshAttributes Attributes(Description);
	Attributes.Register();
	TVertexAttributesRef<FVector3f> Positions = Attributes.GetVertexPositions();
	TVertexInstanceAttributesRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
	TVertexInstanceAttributesRef<FVector2f> Uvs = Attributes.GetVertexInstanceUVs();
	FSkinWeightsVertexAttributesRef Skin = Attributes.GetVertexSkinWeights();
	Uvs.SetNumChannels(3);
	TArray<FPolygonGroupID> Groups;
	TArray<FSkeletalMaterial> Materials;
	for (const FName Name : SlotNames)
	{
		Groups.Add(Description.CreatePolygonGroup());
		Attributes.GetPolygonGroupMaterialSlotNames()[Groups.Last()] = Name;
		Materials.Add(FSkeletalMaterial(Material, Name, Name));
	}
	for (int32 i = 0; i < Count; i += 3)
	{
		const FVector3f Normal = FVector3f(FVector::CrossProduct(Corners[i + 1] - Corners[i], Corners[i + 2] - Corners[i]).GetSafeNormal());
		TArray<FVertexInstanceID> Ids;
		for (const int32 k : { i, i + 2, i + 1 })
		{
			const FVertexID Vertex = Description.CreateVertex();
			Positions[Vertex] = FVector3f(Corners[k]);
			TArray<UE::AnimationCore::FBoneWeight> Held;
			for (int32 b = k * 3; b < k * 3 + 3; ++b)
			{
				if (Weights[b] > 0) Held.Add(UE::AnimationCore::FBoneWeight(static_cast<FBoneIndexType>(BoneIds[b]), Weights[b]));
			}
			Skin.Set(Vertex, Held);
			const FVertexInstanceID Id = Description.CreateVertexInstance(Vertex);
			Normals[Id] = Normal;
			Uvs.Set(Id, 0, FVector2f(Uv[k]));
			Uvs.Set(Id, 1, FVector2f(Look[k]));
			Uvs.Set(Id, 2, FVector2f(Mask[k], 0));
			Ids.Add(Id);
		}
		Description.CreatePolygon(Groups[Slots[i / 3]], Ids);
	}
	FStaticToSkeletalMeshConverter::FInitializationParams Params;
	Params.Materials = Materials;
	const FMeshDescription* Lods[] = { &Description };
	if (!FStaticToSkeletalMeshConverter::InitializeSkeletalMeshFromMeshDescriptions(Mesh, Lods, Bones, Params))
	{
		return false;
	}
	Skeleton->MergeAllBonesToBoneTree(Mesh);
	Mesh->SetSkeleton(Skeleton);
	Skeleton->SetPreviewMesh(Mesh);
	Mesh->PostEditChange();
	Mesh->MarkPackageDirty();
	Skeleton->MarkPackageDirty();
	return true;
#else
	return false;
#endif
}
