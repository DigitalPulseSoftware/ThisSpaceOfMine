// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#include <ClientLib/ClientChunkEntities.hpp>
#include <ClientLib/ClientAssetLibraryAppComponent.hpp>
#include <ClientLib/ClientBlockLibrary.hpp>
#include <ClientLib/ClientConfigs.hpp>
#include <ClientLib/GpuTransferAppComponent.hpp>
#include <ClientLib/RenderConstants.hpp>
#include <CommonLib/ChunkLock.hpp>
#include <CommonLib/ConfigFile.hpp>
#include <CommonLib/Components/ComplexCollisionComponent.hpp>
#include <CommonLib/Components/EntityOwnerComponent.hpp>
#include <Nazara/Core/ApplicationBase.hpp>
#include <Nazara/Core/Clock.hpp>
#include <Nazara/Core/EnttWorld.hpp>
#include <Nazara/Core/IndexBuffer.hpp>
#include <Nazara/Core/SpatialSort.hpp>
#include <Nazara/Core/TaskSchedulerAppComponent.hpp>
#include <Nazara/Core/VertexBuffer.hpp>
#include <Nazara/Core/VertexMapper.hpp>
#include <Nazara/Core/Components/NodeComponent.hpp>
#include <Nazara/Graphics/GraphicalMesh.hpp>
#include <Nazara/Graphics/Graphics.hpp>
#include <Nazara/Graphics/MaterialInstance.hpp>
#include <Nazara/Graphics/Model.hpp>
#include <Nazara/Graphics/TextureAsset.hpp>
#include <Nazara/Graphics/Components/GraphicsComponent.hpp>
#include <Nazara/Graphics/PropertyHandler/BufferPropertyHandler.hpp>
#include <Nazara/Graphics/PropertyHandler/OptionValuePropertyHandler.hpp>
#include <Nazara/Graphics/PropertyHandler/TexturePropertyHandler.hpp>
#include <Nazara/Graphics/PropertyHandler/UniformValuePropertyHandler.hpp>
#include <Nazara/Physics3D/Components/RigidBody3DComponent.hpp>
#include <spdlog/spdlog.h>

namespace tsom
{
	ClientChunkEntities::ClientChunkEntities(Nz::ApplicationBase& app, ConfigFile& config, Nz::EnttWorld& world, std::shared_ptr<ChunkContainer> chunkContainer, const ClientBlockLibrary& blockLibrary, std::size_t layerIndex, bool isStatic) :
	ChunkEntities(app, world, std::move(chunkContainer), blockLibrary, layerIndex, isStatic, NoInit{}),
	m_configFile(config),
	m_isCollisionGenerationEnabled(true)
	{
		auto& clientAssets = app.GetComponent<ClientAssetLibraryAppComponent>();

		// Limit max chunk updates to avoid freezes on LOD switch
		auto& taskScheduler = m_application.GetComponent<Nz::TaskSchedulerAppComponent>();
		m_maxConcurrentJobs = std::max(taskScheduler.GetWorkerCount(), 4u);

		std::shared_ptr<Nz::Material> blockMaterial = clientAssets.QueryMaterial("Chunk");
		if (!blockMaterial)
		{
			auto& materialPassRegistry = Nz::Graphics::Instance()->GetMaterialPassRegistry();
			std::size_t depthPassIndex = materialPassRegistry.GetIndex("DepthPass");
			std::size_t shadowPassIndex = materialPassRegistry.GetIndex("ShadowPass");
			std::size_t forwardPassIndex = materialPassRegistry.GetIndex("ForwardPass");

			auto& renderQueueRegistry = Nz::Graphics::Instance()->GetRenderQueueRegistry();
			std::size_t depthQueue = renderQueueRegistry.GetIndex("DepthOpaque");
			std::size_t forwardOpaqueQueue = renderQueueRegistry.GetIndex("ForwardOpaque");
			std::size_t forwardTransparentQueue = renderQueueRegistry.GetIndex("ForwardTransparent");
			std::size_t shadowQueue = renderQueueRegistry.GetIndex("Shadow");

			Nz::MaterialSettings settings;
			settings.AddValueProperty<Nz::Color>("BaseColor", Nz::Color::White());
			settings.AddValueProperty<bool>("AlphaTest", false);
			settings.AddValueProperty<float>("AlphaTestThreshold", 0.6f);
			settings.AddValueProperty<float>("ShadowMapNormalOffset", 0.f);
			settings.AddValueProperty<float>("ShadowPosScale", 1.f - 0.0025f);
			settings.AddValueProperty<Nz::Vector3f>("TriplanarOffset", Nz::Vector3f::Zero());
			settings.AddBufferProperty("GlobalBlockData");
			settings.AddTextureProperty("BlockTexture1", Nz::ImageType::E2D_Array);
			settings.AddTextureProperty("BlockTexture2", Nz::ImageType::E2D_Array);
			settings.AddTextureProperty("BlockTexture3", Nz::ImageType::E2D_Array);
			settings.AddTextureProperty("BlockTexture4", Nz::ImageType::E2D_Array);

			settings.AddPropertyHandler<Nz::BufferPropertyHandler>("GlobalBlockData");
			settings.AddPropertyHandler<Nz::OptionValuePropertyHandler>("AlphaTest");
			settings.AddPropertyHandler<Nz::TexturePropertyHandler>("BlockTexture1");
			settings.AddPropertyHandler<Nz::TexturePropertyHandler>("BlockTexture2");
			settings.AddPropertyHandler<Nz::TexturePropertyHandler>("BlockTexture3");
			settings.AddPropertyHandler<Nz::TexturePropertyHandler>("BlockTexture4");
			settings.AddPropertyHandler<Nz::UniformValuePropertyHandler>("BaseColor");
			settings.AddPropertyHandler<Nz::UniformValuePropertyHandler>("AlphaTestThreshold");
			settings.AddPropertyHandler<Nz::UniformValuePropertyHandler>("ShadowMapNormalOffset");
			settings.AddPropertyHandler<Nz::UniformValuePropertyHandler>("ShadowPosScale");

			Nz::MaterialPass forwardPass;
			forwardPass.renderQueue = forwardOpaqueQueue;
			forwardPass.states.depthBuffer = true;
			forwardPass.states.depthCompare = Nz::RendererComparison::GreaterOrEqual;
			forwardPass.shaders.push_back(std::make_shared<Nz::UberShader>(nzsl::ShaderStageType::Fragment | nzsl::ShaderStageType::Vertex, "TSOM.BlockPBR"));
			settings.AddPass(forwardPassIndex, forwardPass);

			Nz::MaterialPass depthPass = forwardPass;
			depthPass.renderQueue = depthQueue;
			depthPass.options[nzsl::Ast::HashOption("DepthPass")] = true;
			settings.AddPass(depthPassIndex, depthPass);

			Nz::MaterialPass shadowPass = depthPass;
			shadowPass.renderQueue = shadowQueue;
			shadowPass.options[nzsl::Ast::HashOption("ShadowPass")] = true;
			shadowPass.states.depthCompare = Nz::RendererComparison::LessOrEqual; //< TODO: Reverse depth for shadow pass?
			shadowPass.states.frontFace = Nz::FrontFace::Clockwise;
			shadowPass.states.depthClamp = Nz::Graphics::Instance()->GetGpuDevice()->GetEnabledFeatures().depthClamping;
			settings.AddPass(shadowPassIndex, shadowPass);

			blockMaterial = std::make_shared<Nz::Material>(std::move(settings), "TSOM.BlockPBR");
			clientAssets.RegisterMaterial("Chunk", blockMaterial);
		}

		Nz::TextureSamplerInfo blockSampler;
		blockSampler.anisotropyLevel = 16;
		blockSampler.magFilter = Nz::SamplerFilter::Linear;
		blockSampler.minFilter = Nz::SamplerFilter::Linear;
		blockSampler.wrapModeU = Nz::SamplerWrap::Repeat;
		blockSampler.wrapModeV = Nz::SamplerWrap::Repeat;

		m_chunkMaterial = blockMaterial->Instantiate();
		m_chunkMaterial->SetBufferProperty("GlobalBlockData", blockLibrary.GetGlobalBlockBuffer());
		m_chunkMaterial->SetTextureProperty("BlockTexture1", blockLibrary.GetBlockTexture(CookedBlockRegistry::TextureType::BC1), blockSampler);
		m_chunkMaterial->SetTextureProperty("BlockTexture2", blockLibrary.GetBlockTexture(CookedBlockRegistry::TextureType::BC3), blockSampler);
		m_chunkMaterial->SetTextureProperty("BlockTexture3", blockLibrary.GetBlockTexture(CookedBlockRegistry::TextureType::BC4), blockSampler);
		m_chunkMaterial->SetTextureProperty("BlockTexture4", blockLibrary.GetBlockTexture(CookedBlockRegistry::TextureType::BC5), blockSampler);
		m_chunkMaterial->SetValueProperty("ShadowPosScale", 1.f);
		m_chunkMaterial->SetValueProperty("AlphaTest", true);
		m_chunkMaterial->UpdatePassStates("ShadowPass", [](Nz::RenderStates& states)
		{
			states.frontFace = Nz::FrontFace::CounterClockwise;
			states.depthBias = true;
			states.depthBiasConstantFactor = 2.f;
			states.depthBiasSlopeFactor = 2.5f;
			return true;
		});

		if (blockLibrary.GetLayerData(layerIndex).isBlended)
			m_chunkMaterial->ApplyPreset(Nz::MaterialInstancePreset::AdditiveBlended);

		// VertexDeclaration
		auto NewDeclaration = [](Nz::VertexInputRate inputRate, std::initializer_list<Nz::VertexDeclaration::ComponentEntry> components)
		{
			return std::make_shared<Nz::VertexDeclaration>(inputRate, components);
		};

		m_chunkVertexDeclaration = NewDeclaration(Nz::VertexInputRate::Vertex, {
			{
				Nz::VertexComponent::Position,
				Nz::ComponentType::Float3,
				0
			},
			{
				Nz::VertexComponent::Normal,
				Nz::ComponentType::Float3,
				0
			},
			{
				Nz::VertexComponent::Userdata,
				Nz::ComponentType::UInt1,
				0
			}
		});

		m_onChunkNormalSmoothAngleUpdatedSlot.Connect(m_configFile.GetFloatUpdateSignal(Config::Chunk_NormalSmoothAngle), [this](double /*newValue*/)
		{
			RebuildAllChunks();
		});

		FillChunks();
	}

	ClientChunkEntities::~ClientChunkEntities() = default;

	std::vector<ChunkVertex> ClientChunkEntities::BuildMesh(const Chunk& chunk)
	{
		std::vector<ChunkVertex> vertices;

		unsigned int faceCount = 0;
		auto AddFace = [&](const Nz::Vector3ui& /*blockIndices*/, Direction /*direction*/)
		{
			faceCount++;

			std::size_t posIndex = vertices.size();
			vertices.resize(posIndex + 4);

			Chunk::VertexAttributes vertexAttributes;
			vertexAttributes.position = Nz::SparsePtr<Nz::Vector3f>(&vertices[posIndex].position, sizeof(vertices.front()));
			vertexAttributes.normal = Nz::SparsePtr<Nz::Vector3f>(&vertices[posIndex].normal, sizeof(vertices.front()));
			vertexAttributes.blockIndex = Nz::SparsePtr<Nz::UInt32>(&vertices[posIndex].blockIndex, sizeof(vertices.front()));

			return vertexAttributes;
		};

		chunk.BuildMesh(m_layerIndex, AddFace);
		if (faceCount == 0)
			return {};

#ifndef NAZARA_DEBUG
		Nz::DegreeAnglef smoothLimitAngle = m_configFile.GetFloatValue<float>(Config::Chunk_NormalSmoothAngle);
		if (smoothLimitAngle > 0.0f)
		{
			Nz::SparsePtr<Nz::Vector3f> normals(&vertices[0].normal, sizeof(vertices.front()));
			Nz::SparsePtr<Nz::Vector3f> positions(&vertices[0].position, sizeof(vertices.front()));

			std::vector<Nz::Vector3f> newNormals(vertices.size());

			Nz::SpatialSort spatialSort;
			spatialSort.Append(positions, vertices.size());

			std::vector<Nz::UInt32> sortResult;

			float fLimit = smoothLimitAngle.GetCos();
			for (Nz::UInt32 vertexIndex = 0; vertexIndex < vertices.size(); ++vertexIndex)
			{
				sortResult.clear();
				spatialSort.FindPositions(positions[vertexIndex], 0.01f, sortResult);

				Nz::Vector3f vertexNormal = normals[vertexIndex];

				Nz::Vector3f normalSum = vertexNormal;
				for (Nz::UInt32 resultIndex : sortResult)
				{
					if (vertexIndex == resultIndex)
						continue;

					Nz::Vector3f normal = normals[resultIndex];
					if (Nz::Vector3f::DotProduct(normal, vertexNormal) >= fLimit)
						normalSum += normal;
				}

				newNormals[vertexIndex] = normalSum.Normalize();
			}

			for (Nz::UInt32 vertexIndex = 0; vertexIndex < vertices.size(); ++vertexIndex)
				normals[vertexIndex] = newNormals[vertexIndex];
		}
#endif

		return vertices;
	}

	auto ClientChunkEntities::ProcessChunkUpdate(const Chunk& chunk, NeighborChunkMask neighborMask) -> ColliderModelUpdateJob*
	{
		// Try to cancel current update job to void useless work
		if (auto it = m_updateJobs.find(chunk.GetIndices()); it != m_updateJobs.end())
		{
			UpdateJob& job = *it->second;
			job.cancelled = true;
		}

		auto& gpuTransfers = m_application.GetComponent<GpuTransferAppComponent>();

		std::shared_ptr<ColliderModelUpdateJob> updateJob = std::make_shared<ColliderModelUpdateJob>();
		updateJob->chunk = chunk.shared_from_this();
		updateJob->chunkContainer = m_chunkContainer;

		updateJob->applyFunc = [this](const ChunkIndices& chunkIndices, UpdateJob&& job)
		{
			ColliderModelUpdateJob&& colliderUpdateJob = static_cast<ColliderModelUpdateJob&&>(job);

			entt::handle chunkEntity = CreateOrGetChunkEntity(chunkIndices);

			if (m_isCollisionGenerationEnabled)
				UpdateChunkCollider(chunkIndices, std::move(colliderUpdateJob.collider));

			if (!colliderUpdateJob.vertices.empty())
			{
				const ClientBlockLibrary& clientBlockLibrary = Nz::SafeCast<const ClientBlockLibrary&>(m_blockLibrary);
				Nz::UInt32 faceCount = colliderUpdateJob.vertices.size() / 4;

				std::shared_ptr<Nz::GraphicalMesh> gfxMesh = std::make_shared<Nz::GraphicalMesh>();
				gfxMesh->AddSubmesh({
					.indexBuffer = clientBlockLibrary.GetChunkIndexBuffer(faceCount),
					.vertexBuffer = std::move(colliderUpdateJob.vertexBuffer),
					.vertexDeclaration = m_chunkVertexDeclaration,
					.aabb = colliderUpdateJob.aabb,
					.indexType = Nz::IndexType::U32,
					.indexCount = faceCount * 6
				});

				auto& gfxComponent = chunkEntity.get_or_emplace<Nz::GraphicsComponent>();
				gfxComponent.Clear();

				std::shared_ptr<Nz::Model> model = std::make_shared<Nz::Model>(std::move(gfxMesh));
				model->SetMaterial(0, m_chunkMaterial);
				model->UpdateRenderLayer(m_blockLibrary.GetLayerData(m_layerIndex).renderLayer);

				gfxComponent.AttachRenderable(std::move(model), tsom::Constants::RenderMask3D);

#if 0
				if (m_isCollisionGenerationEnabled)
					UpdateChunkDebugCollider(chunkEntity);
#endif
			}
			else
			{
				// Remove previous mesh
				if (auto* gfxComponent = chunkEntity.try_get<Nz::GraphicsComponent>())
					gfxComponent->Clear();
			}
		};

		updateJob->taskCount = 0;
		if (chunk.HasContent())
		{
			auto& taskScheduler = m_application.GetComponent<Nz::TaskSchedulerAppComponent>();
			if (m_isCollisionGenerationEnabled)
			{
				updateJob->taskCount++;
				taskScheduler.AddTask([this, updateJob]
				{
					if (updateJob->cancelled)
						return;

					ChunkReadLock lock(updateJob->chunk.get());
					if (updateJob->chunk->HasContent()) //< We need to re-check because the chunk may have lost its content (become full empty) since task was scheduled
						updateJob->collider = updateJob->chunk->BuildCollider(m_layerIndex, m_requiresDynamicColliders);

					updateJob->jobDone++;
				});
			}

			updateJob->taskCount++;
			taskScheduler.AddTask([this, &gpuTransfers, updateJob]
			{
				if (updateJob->cancelled)
					return;

				// FIXME: If ClientChunkEntities is deleted before job finished, it can result in a crash
				ChunkReadLock lock(updateJob->chunk.get());
				if (updateJob->chunk->HasContent()) //< We need to re-check because the chunk may have lost its content (become full empty) since task was scheduled
				{
					updateJob->vertices = BuildMesh(*updateJob->chunk);
					if (!updateJob->vertices.empty())
					{
						updateJob->aabb = Nz::ComputeAABB(Nz::SparsePtr<const Nz::Vector3f>(&updateJob->vertices[0].position, sizeof(ChunkVertex)), Nz::SafeCaster(updateJob->vertices.size()));

						// TODO: handle resizable bar path here

						updateJob->taskCount++;
						gpuTransfers.RecordAsyncCommands([updateJob](Nz::GpuAsyncCommands& asyncTransfer)
						{
							Nz::GpuDevice& gpuDevice = *Nz::Graphics::Instance()->GetGpuDevice();
							updateJob->vertexBuffer = gpuDevice.InstantiateBuffer(updateJob->vertices.size() * sizeof(ChunkVertex), Nz::BufferUsage::VertexBuffer | Nz::BufferUsage::DeviceLocal);
							updateJob->vertexBuffer->Fill(asyncTransfer, updateJob->vertices.data(), 0, updateJob->vertices.size() * sizeof(ChunkVertex));
							asyncTransfer.AddCompletionCallback([updateJob]
							{
								updateJob->jobDone++;
							});
						});
					}
				}

				updateJob->jobDone++;
			});

			// Add neighbor chunks
			for (NeighborChunk neighborChunk : neighborMask)
			{
				ChunkIndices neighborIndices = chunk.GetIndices() + s_neighborChunkOffset[neighborChunk];
				const Chunk* neighborChunkPtr = m_chunkContainer->GetChunk(neighborIndices);
				if (!neighborChunkPtr || !neighborChunkPtr->HasContent() || !neighborChunkPtr->IsLayerRegistered(m_layerIndex))
					continue;

				updateJob->chunkDependencies.push_back(neighborIndices);

				// Trigger our neighbor update
				if (!m_updateJobs.contains(neighborIndices))
					ProcessChunkUpdate(*neighborChunkPtr, 0);
			}
		}
		else if (auto chunkEntityIt = m_chunkEntities.find(chunk.GetIndices()); chunkEntityIt != m_chunkEntities.end())
		{
			chunkEntityIt.value().destroy();
			m_chunkEntities.erase(chunkEntityIt);
		}

		ColliderModelUpdateJob* jobPtr = updateJob.get();
		m_updateJobs.insert_or_assign(chunk.GetIndices(), std::move(updateJob));

		return jobPtr;
	}

	void ClientChunkEntities::UpdateChunkDebugCollider(entt::handle chunkEntity)
	{
		auto& rigidBodyComponent = chunkEntity.get<Nz::RigidBody3DComponent>();
		const std::shared_ptr<Nz::Collider3D>& collider = rigidBodyComponent.GetCollider();
		if (collider->GetType() == Nz::ColliderType3D::Empty)
			return;

		if (!m_debugColliderMat)
		{
			m_debugColliderMat = Nz::MaterialInstance::Instantiate(Nz::MaterialType::Basic);
			m_debugColliderMat->ApplyPreset(Nz::MaterialInstancePreset::ReverseZ);
			m_debugColliderMat->SetValueProperty("BaseColor", Nz::Color::Green());
			m_debugColliderMat->UpdatePassesStates([](Nz::RenderStates& states)
			{
				states.primitiveMode = Nz::PrimitiveMode::LineList;
				return true;
			});
		}

		std::shared_ptr<Nz::StaticMesh> colliderSubmesh = collider->GenerateDebugMesh();
		if (!colliderSubmesh)
			return;

		std::shared_ptr<Nz::Mesh> colliderMesh = Nz::Mesh::Build(std::move(colliderSubmesh));
		std::shared_ptr<Nz::GraphicalMesh> colliderGraphicalMesh = Nz::GraphicalMesh::BuildFromMesh(*colliderMesh);

		std::shared_ptr<Nz::Model> colliderModel = std::make_shared<Nz::Model>(colliderGraphicalMesh);
		for (std::size_t i = 0; i < colliderModel->GetSubmeshCount(); ++i)
			colliderModel->SetMaterial(i, m_debugColliderMat);

		auto& gfxComponent = chunkEntity.get_or_emplace<Nz::GraphicsComponent>();
		gfxComponent.AttachRenderable(std::move(colliderModel), tsom::Constants::RenderMask3D);
	}
}
