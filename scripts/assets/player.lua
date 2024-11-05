local referenceSkeleton

local meshParams = {
	mesh = {
        vertexDeclaration = VertexDeclaration.Get(VertexLayout.XYZ_Normal_UV_Tangent_Skinning),
        vertexOffset = Vec3(0.0, -0.826, 0.0),
		vertexRotation = EulerAngles(180, 0, 0),
		vertexScale = Vec3(1.0 / 10.0)
	},
    meshCallback = function (mesh)
        referenceSkeleton = mesh:GetSkeleton()
    end,
	loadMaterials = false
}

local player = Model.Load("assets/Player/Idle.fbx", meshParams)

AssetLibrary.RegisterModel("player", player)

local animParams = {
    skeleton = referenceSkeleton,
    jointOffset = meshParams.mesh.vertexOffset,
    jointRotation = meshParams.mesh.vertexRotation,
    jointScale = meshParams.mesh.vertexScale,
}

AssetLibrary.RegisterAnimation("player_idle", Animation.Load("assets/Player/Idle.fbx", animParams))
AssetLibrary.RegisterAnimation("player_running", Animation.Load("assets/Player/Running.fbx", animParams))
AssetLibrary.RegisterAnimation("player_walking", Animation.Load("assets/Player/Walking.fbx", animParams))
