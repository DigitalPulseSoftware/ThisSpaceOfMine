// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#include <ClientLib/ClientAssetLibraryAppComponent.hpp>
#include <CommonLib/DownloadManager.hpp>
#include <CommonLib/GameConstants.hpp>
#include <CommonLib/UpdaterAppComponent.hpp>
#include <CommonLib/Utils.hpp>
#include <Nazara/Core/ApplicationBase.hpp>
#include <Nazara/Core/FilesystemAppComponent.hpp>
#include <Nazara/Core/Primitive.hpp>
#include <Nazara/Graphics/Graphics.hpp>
#include <Nazara/Graphics/Material.hpp>
#include <Nazara/Graphics/MaterialSettings.hpp>
#include <Nazara/Graphics/PredefinedMaterials.hpp>
#include <Nazara/Graphics/TextureAsset.hpp>
#include <Nazara/Graphics/PropertyHandler/TexturePropertyHandler.hpp>
#include <Nazara/Graphics/PropertyHandler/UniformValuePropertyHandler.hpp>
#include <Nazara/Platform/MessageBox.hpp>
#include <spdlog/spdlog.h>

namespace tsom
{
	ClientAssetLibraryAppComponent::ClientAssetLibraryAppComponent(Nz::ApplicationBase& app) :
	ApplicationComponent(app)
	{
	}

	bool ClientAssetLibraryAppComponent::CheckAssets()
	{
		auto& app = GetApp();

		std::filesystem::path assetPath = Nz::Utf8Path("CookedAssets");
		if (!std::filesystem::is_directory(assetPath))
		{
			spdlog::error("assets are missing!");

			if (auto* updater = app.TryGetComponent<UpdaterAppComponent>())
			{
				Nz::MessageBox requestBox(Nz::MessageBoxType::Info, "Missing assets folder", "The assets folder was not found.\nDownload assets?");
				requestBox.AddButton(0, Nz::MessageBoxStandardButton::No);
				requestBox.AddButton(1, Nz::MessageBoxStandardButton::Yes);
				if (auto result = requestBox.Show(); !result)
				{
					spdlog::error("failed to open the prompt message box: {0}!", result.GetError());
					app.Quit();
					return false;
				}
				else if (result.GetValue() != 1)
				{
					app.Quit();
					return false;
				}

				updater->FetchLastVersion(false, [updater](Nz::Result<UpdateInfo, std::string>&& result)
				{
					if (!result)
					{
						Nz::MessageBox errorBox(Nz::MessageBoxType::Error, "Asset download failed", "Failed to fetch asset info: " + result.GetError());
						errorBox.AddButton(0, Nz::MessageBoxStandardButton::Close);

						if (auto result = errorBox.Show(); !result)
							spdlog::error("failed to open the error message box: {0}!", result.GetError());

						Nz::ApplicationBase::Instance()->Quit();
						return;
					}

					updater->OnUpdateFailed.Connect([]
					{
						Nz::MessageBox errorBox(Nz::MessageBoxType::Error, "Asset download failed", "Failed to download assets");
						errorBox.AddButton(0, Nz::MessageBoxStandardButton::Close);

						if (auto result = errorBox.Show(); !result)
							spdlog::error("failed to open the error message box: {0}!", result.GetError());

						Nz::ApplicationBase::Instance()->Quit();
					});

					updater->OnDownloadProgress.Connect([lastPrint = Nz::MillisecondClock()](std::size_t activeDownloadCount, Nz::UInt64 downloaded, Nz::UInt64 total) mutable
					{
						if (lastPrint.RestartIfOver(Nz::Time::Second()))
							spdlog::info("downloading {} file(s) ({}/{}) - {}%", activeDownloadCount, ByteToString(downloaded), ByteToString(total), 100 * downloaded / total);
					});

					updater->OnUpdateStarting.Connect([]
					{
						spdlog::info("update is starting...");
					});

					updater->DownloadAndUpdate(result.GetValue(), true, false, true, true);
				});
			}
			else
			{
				Nz::MessageBox errorBox(Nz::MessageBoxType::Error, "Missing assets folder", "The assets folder was not found, it should be located next to the executable.");
				errorBox.AddButton(0, Nz::MessageBoxStandardButton::Close);

				if (auto result = errorBox.Show(); !result)
					spdlog::error("failed to open the error message box: {0}!", result.GetError());

				app.Quit();
			}

			return false;
		}

		std::filesystem::path scriptPath = Nz::Utf8Path("scripts");
		if (!std::filesystem::is_directory(scriptPath))
		{
			spdlog::critical("scripts are missing!");
			app.Quit();
			return false;
		}

		auto& filesystem = app.GetComponent<Nz::FilesystemAppComponent>();
		filesystem.Mount("CookedAssets", Nz::Utf8Path("CookedAssets"));
		filesystem.Mount("scripts", scriptPath);

		Nz::Graphics* graphics = Nz::Graphics::Instance();
		graphics->GetShaderModuleResolver()->RegisterDirectory(Nz::Utf8Path("CookedAssets/Shaders"), true);

		auto& commandLineParams = GetApp().GetCommandLineParameters();
		if (commandLineParams.HasFlag("dev-assets"))
		{
			filesystem.Mount("CookedAssets/Passes", Nz::Utf8Path("assets/Passes"));
			filesystem.Mount("CookedAssets/Shaders", Nz::Utf8Path("assets/Shaders"));

			graphics->GetShaderModuleResolver()->RegisterDirectory(Nz::Utf8Path("assets/Shaders"), true);
		}

		RegisterLeafPBRMaterial();
		RegisterPBRMaterial();
		RegisterSkyboxMaterial();
		RegisterSkyboxCube();
		return true;
	}

	void ClientAssetLibraryAppComponent::RegisterLeafPBRMaterial()
	{
		Nz::MaterialSettings settings;
		Nz::PredefinedMaterials::AddBasicSettings(settings);
		Nz::PredefinedMaterials::AddPbrSettings(settings);

		auto& renderQueueRegistry = Nz::Graphics::Instance()->GetRenderQueueRegistry();
		std::size_t depthQueue = renderQueueRegistry.GetIndex("DepthOpaque");
		std::size_t forwardOpaqueQueue = renderQueueRegistry.GetIndex("ForwardOpaque");
		std::size_t shadowQueue = renderQueueRegistry.GetIndex("Shadow");

		Nz::MaterialPass forwardPass;
		forwardPass.renderQueue = forwardOpaqueQueue;
		forwardPass.states.depthBuffer = true;
		forwardPass.states.depthCompare = Nz::RendererComparison::GreaterOrEqual;
		forwardPass.shaders.push_back(std::make_shared<Nz::UberShader>(nzsl::ShaderStageType::Fragment | nzsl::ShaderStageType::Vertex, "TSOM.LeafPBRMaterial"));
		settings.AddPass("ForwardPass", forwardPass);

		Nz::MaterialPass depthPass = forwardPass;
		depthPass.renderQueue = depthQueue;
		depthPass.options[nzsl::Ast::HashOption("DepthPass")] = true;
		settings.AddPass("DepthPass", depthPass);

		Nz::MaterialPass shadowPass = depthPass;
		shadowPass.renderQueue = shadowQueue;
		shadowPass.options[nzsl::Ast::HashOption("ShadowPass")] = true;
		shadowPass.states.depthCompare = Nz::RendererComparison::LessOrEqual; //< TODO: Reverse depth for shadow pass?
		shadowPass.states.frontFace = Nz::FrontFace::Clockwise;
		shadowPass.states.depthClamp = Nz::Graphics::Instance()->GetGpuDevice()->GetEnabledFeatures().depthClamping;
		settings.AddPass("ShadowPass", shadowPass);

		RegisterMaterial("LeafPBRMaterial", std::make_shared<Nz::Material>(std::move(settings), "TSOM.LeafPBRMaterial"));
	}

	void ClientAssetLibraryAppComponent::RegisterPBRMaterial()
	{
		Nz::MaterialSettings settings;
		Nz::PredefinedMaterials::AddBasicSettings(settings);
		Nz::PredefinedMaterials::AddPbrSettings(settings);
		settings.AddTextureProperty("AmbientOcclusionMap", Nz::ImageType::E2D);
		settings.AddTextureProperty("MetallicRoughnessMap", Nz::ImageType::E2D);
		settings.AddPropertyHandler(std::make_unique<Nz::TexturePropertyHandler>("AmbientOcclusionMap", "HasAmbientOcclusionTexture"));
		settings.AddPropertyHandler(std::make_unique<Nz::TexturePropertyHandler>("MetallicRoughnessMap", "MetallicMap", "HasMetallicRoughnessTexture"));

		auto& renderQueueRegistry = Nz::Graphics::Instance()->GetRenderQueueRegistry();
		std::size_t depthQueue = renderQueueRegistry.GetIndex("DepthOpaque");
		std::size_t forwardOpaqueQueue = renderQueueRegistry.GetIndex("ForwardOpaque");
		std::size_t shadowQueue = renderQueueRegistry.GetIndex("Shadow");

		Nz::MaterialPass forwardPass;
		forwardPass.renderQueue = forwardOpaqueQueue;
		forwardPass.states.depthBuffer = true;
		forwardPass.states.depthCompare = Nz::RendererComparison::GreaterOrEqual;
		forwardPass.shaders.push_back(std::make_shared<Nz::UberShader>(nzsl::ShaderStageType::Fragment | nzsl::ShaderStageType::Vertex, "TSOM.PhysicallyBasedMaterial"));
		settings.AddPass("ForwardPass", forwardPass);

		Nz::MaterialPass depthPass = forwardPass;
		depthPass.renderQueue = depthQueue;
		depthPass.options[nzsl::Ast::HashOption("DepthPass")] = true;
		settings.AddPass("DepthPass", depthPass);

		Nz::MaterialPass shadowPass = depthPass;
		shadowPass.renderQueue = shadowQueue;
		shadowPass.options[nzsl::Ast::HashOption("ShadowPass")] = true;
		shadowPass.states.depthCompare = Nz::RendererComparison::LessOrEqual; //< TODO: Reverse depth for shadow pass?
		shadowPass.states.frontFace = Nz::FrontFace::Clockwise;
		shadowPass.states.depthClamp = Nz::Graphics::Instance()->GetGpuDevice()->GetEnabledFeatures().depthClamping;
		settings.AddPass("ShadowPass", shadowPass);

		RegisterMaterial("PBRMaterial", std::make_shared<Nz::Material>(std::move(settings), "TSOM.PhysicallyBasedMaterial"));
	}

	void ClientAssetLibraryAppComponent::RegisterSkyboxCube()
	{
		const std::shared_ptr<Nz::Material>& skyboxMaterial = GetMaterial("Skybox");
		auto& filesystem = GetApp().GetComponent<Nz::FilesystemAppComponent>();

		// Instantiate the material to use it, and configure it (texture + cull front faces as the render is from the inside)
		std::shared_ptr<Nz::MaterialInstance> skyboxMat = skyboxMaterial->Instantiate();
		skyboxMat->SetTextureProperty("BaseColorMap", filesystem.Open<Nz::TextureAsset>("CookedAssets/Textures/GameSkybox.dds", { .sRGB = true }));
		skyboxMat->UpdatePassesStates([](Nz::RenderStates& states)
		{
			states.faceCulling = Nz::FaceCulling::Front;
			return true;
		});

		// Create a cube mesh with only position
		Nz::MeshParams meshPrimitiveParams;
		meshPrimitiveParams.vertexDeclaration = Nz::VertexDeclaration::Get(Nz::VertexLayout::XYZ);

		std::shared_ptr<Nz::GraphicalMesh> skyboxMeshGfx = Nz::GraphicalMesh::Build(Nz::Primitive::Box(Nz::Vector3f::Unit() * 10.f, Nz::Vector2ui(0u), Nz::Matrix4f::Identity(), Nz::Rectf(0.f, 0.f, 1.f, 1.f)), meshPrimitiveParams);

		// Setup the model (mesh + material instance)
		std::shared_ptr<Nz::Model> skyboxModel = std::make_shared<Nz::Model>(std::move(skyboxMeshGfx));
		skyboxModel->SetMaterial(0, skyboxMat);

		RegisterModel("SkyboxCube", std::move(skyboxModel));
	}

	void ClientAssetLibraryAppComponent::RegisterSkyboxMaterial()
	{
		auto& renderQueueRegistry = Nz::Graphics::Instance()->GetRenderQueueRegistry();
		std::size_t forwardOpaqueQueue = renderQueueRegistry.GetIndex("ForwardOpaque");

		// Create a new material (custom properties + shaders) for the skybox
		Nz::MaterialSettings skyboxSettings;
		skyboxSettings.AddValueProperty<Nz::Color>("BaseColor", Nz::Color::White());
		skyboxSettings.AddTextureProperty("BaseColorMap", Nz::ImageType::Cubemap);
		skyboxSettings.AddPropertyHandler(std::make_unique<Nz::TexturePropertyHandler>("BaseColorMap", "HasBaseColorTexture"));
		skyboxSettings.AddPropertyHandler(std::make_unique<Nz::UniformValuePropertyHandler>("BaseColor"));

		// Setup only a forward pass (using the SkyboxMaterial module)
		Nz::MaterialPass forwardPass;
		forwardPass.renderQueue = forwardOpaqueQueue;
		forwardPass.states.depthBuffer = true;
		forwardPass.states.depthCompare = Nz::RendererComparison::GreaterOrEqual;
		forwardPass.shaders.push_back(std::make_shared<Nz::UberShader>(nzsl::ShaderStageType::Fragment | nzsl::ShaderStageType::Vertex, "TSOM.SkyboxMaterial"));
		skyboxSettings.AddPass("ForwardPass", forwardPass);

		// Finalize the material (using TSOM.SkyboxMaterial module as a reference for shader reflection)
		RegisterMaterial("Skybox", std::make_shared<Nz::Material>(std::move(skyboxSettings), "TSOM.SkyboxMaterial"));
	}
}
