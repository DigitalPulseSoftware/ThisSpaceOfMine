local settings = MaterialSettings.new()
PredefinedMaterials.AddBasicSettings(settings)
PredefinedMaterials.AddPbrSettings(settings)

settings:AddTextureProperty("AmbientOcclusionMap", ImageType.E2D)
settings:AddTextureProperty("MetalnessSmoothnessMap", ImageType.E2D)

settings:AddPropertyHandler(TexturePropertyHandler.new("AmbientOcclusionMap", "HasAmbientOcclusionTexture"))
settings:AddPropertyHandler(TexturePropertyHandler.new("MetalnessSmoothnessMap", "HasMetalnessSmoothnessTexture"))

local passSettings = {
    states = RenderStates.new()
}

passSettings.states.depthBuffer = true


-- TODO: Shaders

-- TOOD: Passes
settings:AddPass("ForwardPass", passSettings)

passSettings.options["DepthPass"] = true
settings:AddPass("DepthPass", passSettings)

passSettings.options["ShadowPass"] = true
passSettings.states.frontFace = FrontFace.Clockwise
settings:AddPass("ShadowPass", passSettings)

passSettings.options["DistanceDepth"] = true
settings:AddPass("DistanceShadowPass", passSettings)

local playerMaterial = Material.new(settings, "TSOM.PlayerPBR")

local playerMatInstance = playerMaterial:Instantiate()
playerMatInstance:SetTextureProperty("BaseColorMap", TextureAsset.Open("assets/Player/Textures/Soldier_AlbedoTransparency.png", { .sRGB = true }));
playerMatInstance:SetTextureProperty("AmbientOcclusionMap", TextureAsset.Open("assets/Player/Textures/Soldier_AO.png"));
playerMatInstance:SetTextureProperty("MetalnessSmoothnessMap", TextureAsset.Open("assets/Player/Textures/Soldier_Normal.png"));
playerMatInstance:SetTextureProperty("NormalMap", TextureAsset.Open("assets/Player/Textures/Soldier_Normal.png"));

AssetLibrary.RegisterMaterialInstance("player", playerMatInstance)
