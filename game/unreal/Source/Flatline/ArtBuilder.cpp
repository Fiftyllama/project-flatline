#include "ArtBuilder.h"

#include "Engine/StaticMesh.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"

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
