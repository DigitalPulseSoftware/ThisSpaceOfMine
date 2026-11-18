// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#include <Game/States/BackgroundState.hpp>
#include <ClientLib/RenderConstants.hpp>
#include <CommonLib/Utility/RandomNumberGenerator.hpp>
#include <Nazara/Core/ApplicationBase.hpp>
#include <Nazara/Core/FilesystemAppComponent.hpp>
#include <Nazara/Core/Primitive.hpp>
#include <Nazara/Core/StateMachine.hpp>
#include <Nazara/Core/Components/NodeComponent.hpp>
#include <Nazara/Graphics/Graphics.hpp>
#include <Nazara/Graphics/Material.hpp>
#include <Nazara/Graphics/MaterialInstance.hpp>
#include <Nazara/Graphics/Model.hpp>
#include <Nazara/Graphics/PipelinePassList.hpp>
#include <Nazara/Graphics/TextureAsset.hpp>
#include <Nazara/Graphics/Components/CameraComponent.hpp>
#include <Nazara/Graphics/PropertyHandler/TexturePropertyHandler.hpp>
#include <Nazara/Graphics/PropertyHandler/UniformValuePropertyHandler.hpp>
#include <fmt/format.h>

namespace tsom
{
	BackgroundState::BackgroundState(std::shared_ptr<StateData> stateData) :
	WidgetState(stateData)
	{
		auto& filesystem = stateData->app->GetComponent<Nz::FilesystemAppComponent>();

		m_camera = CreateEntity();
		{
			std::random_device rd;
			std::uniform_real_distribution<float> dis(-180.f, 180.f);

			auto& cameraNode = m_camera.emplace<Nz::NodeComponent>();
			cameraNode.SetRotation(Nz::EulerAnglesf(dis(rd), dis(rd), dis(rd)));

			auto skyboxPasses = filesystem.Load<Nz::PipelinePassList>("CookedAssets/Passes/skybox.passlist");

			auto& cameraComponent = m_camera.emplace<Nz::CameraComponent>(GetStateData().renderTarget, std::move(skyboxPasses), Nz::ProjectionType::Perspective);
			cameraComponent.UpdateClearDepth(0.f);
			cameraComponent.UpdateFOV(Nz::DegreeAnglef(45.f));
			cameraComponent.UpdateRenderMask(tsom::Constants::RenderMask3D);
			cameraComponent.UpdateRenderOrder(-1);
			cameraComponent.EnableReversedZ(true);
		}

		m_skybox = CreateEntity();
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

			// Finalize the material (using SkyboxMaterial module as a reference for shader reflection)
			std::shared_ptr<Nz::Material> skyboxMaterial = std::make_shared<Nz::Material>(std::move(skyboxSettings), "TSOM.SkyboxMaterial");

			// Load a random skybox
			std::shared_ptr<Nz::TextureAsset> skyboxTexture;

			std::vector<std::string> skyboxFilenames;
			filesystem.IterateOnDirectory("CookedAssets/Textures/Menu", [&](std::string_view filename, const Nz::VirtualDirectory::Entry& entry)
			{
				if (!std::holds_alternative<Nz::VirtualDirectory::FileEntry>(entry) || !Nz::EndsWith(filename, ".dds"))
					return;

				skyboxFilenames.emplace_back(filename);
			});

			if (!skyboxFilenames.empty())
			{
				RandomNumberGenerator& rng = RandomNumberGenerator::GetThreadGenerator();
				std::string_view skyboxName = skyboxFilenames[rng.RandomInteger<std::size_t>(0, skyboxFilenames.size() - 1)];

				std::shared_ptr<Nz::Image> skybox = filesystem.Load<Nz::Image>(fmt::format("CookedAssets/Textures/Menu/{}", skyboxName));
				skyboxTexture = Nz::TextureAsset::CreateFromImage(std::move(*skybox));
			}

			// Instantiate the material to use it, and configure it (texture + cull front faces as the render is from the inside)
			std::shared_ptr<Nz::MaterialInstance> skyboxMat = skyboxMaterial->Instantiate();
			skyboxMat->SetTextureProperty("BaseColorMap", skyboxTexture);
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

			// Attach the model to the entity
			m_skybox.emplace<Nz::GraphicsComponent>(std::move(skyboxModel));

			// Setup entity position and attach it to the camera (position only, camera rotation does not impact skybox)
			auto& skyboxNode = m_skybox.emplace<Nz::NodeComponent>();
			skyboxNode.SetInheritRotation(false);
		}
	}

	bool BackgroundState::Update(Nz::StateMachine& fsm, Nz::Time elapsedTime)
	{
		float dt = elapsedTime.AsSeconds();
		m_camera.get<Nz::NodeComponent>().Rotate(Nz::EulerAnglesf(dt, dt * 1.5f, dt * -0.5f));

		return true;
	}
}
