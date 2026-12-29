// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#include <ClientLib/ClientSessionHandler.hpp>
#include <ClientLib/ClientAssetLibraryAppComponent.hpp>
#include <ClientLib/ClientBlockLibrary.hpp>
#include <ClientLib/ClientChunkEntities.hpp>
#include <ClientLib/PlayerAnimationController.hpp>
#include <ClientLib/RenderConstants.hpp>
#include <ClientLib/Components/AnimationComponent.hpp>
#include <ClientLib/Components/ChunkNetworkMapComponent.hpp>
#include <ClientLib/Components/ClientEntityNetworkIndex.hpp>
#include <ClientLib/Components/EnvironmentComponent.hpp>
#include <ClientLib/Components/NetworkInterpolationComponent.hpp>
#include <ClientLib/Components/PhysicsInterpolationComponent.hpp>
#include <ClientLib/Components/TransformCopyComponent.hpp>
#include <ClientLib/Entities/ClientChunkClassLibrary.hpp>
#include <ClientLib/Entities/ClientEntityClassLibrary.hpp>
#include <ClientLib/Scripting/ClientAssetScriptingLibrary.hpp>
#include <ClientLib/Scripting/ClientEntityScriptingLibrary.hpp>
#include <ClientLib/Scripting/ClientScriptingLibrary.hpp>
#include <CommonLib/ChunkLock.hpp>
#include <CommonLib/GameConstants.hpp>
#include <CommonLib/NetworkSession.hpp>
#include <CommonLib/PhysicsConstants.hpp>
#include <CommonLib/Planet.hpp>
#include <CommonLib/Ship.hpp>
#include <CommonLib/Components/ChunkContainerComponent.hpp>
#include <CommonLib/Components/ClassInstanceComponent.hpp>
#include <CommonLib/Components/DistributionComponent.hpp>
#include <CommonLib/Components/EntityOwnerComponent.hpp>
#include <CommonLib/Components/PlanetComponent.hpp>
#include <CommonLib/Components/ShipComponent.hpp>
#include <CommonLib/Scripting/BaseScriptingLibrary.hpp>
#include <CommonLib/Scripting/MathScriptingLibrary.hpp>
#include <CommonLib/Scripting/SharedEntityScriptingLibrary.hpp>
#include <CommonLib/Utility/SpaceTransformations.hpp>
#include <Nazara/Audio/SoundBuffer.hpp>
#include <Nazara/Core/ApplicationBase.hpp>
#include <Nazara/Core/EnttWorld.hpp>
#include <Nazara/Core/FilesystemAppComponent.hpp>
#include <Nazara/Core/Components/LifetimeComponent.hpp>
#include <Nazara/Core/Components/NodeComponent.hpp>
#include <Nazara/Core/Components/SkeletonComponent.hpp>
#include <Nazara/Graphics/Graphics.hpp>
#include <Nazara/Graphics/MaterialInstance.hpp>
#include <Nazara/Graphics/Model.hpp>
#include <Nazara/Graphics/PredefinedMaterials.hpp>
#include <Nazara/Graphics/TextSprite.hpp>
#include <Nazara/Graphics/TextureAsset.hpp>
#include <Nazara/Graphics/Components/GraphicsComponent.hpp>
#include <Nazara/Physics3D/Collider3D.hpp>
#include <Nazara/Physics3D/Components/PhysCharacter3DComponent.hpp>
#include <Nazara/Physics3D/Components/RigidBody3DComponent.hpp>
#include <Nazara/TextRenderer/SimpleTextDrawer.hpp>
#include <spdlog/spdlog.h>

namespace tsom
{
	namespace NAZARA_ANONYMOUS_NAMESPACE
	{
		constexpr SessionHandler::SendAttributeTable s_packetAttributes = SessionHandler::BuildAttributeTable({
			{ PacketIndex<Packets::C_AuthRequest>,         { .channel = 0, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::C_ConnectEntities>,     { .channel = 1, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::C_EntityProcedureCall>, { .channel = 1, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::C_ExitShipControl>,     { .channel = 1, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::C_Interact>,            { .channel = 1, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::C_GrabEntity>,          { .channel = 1, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::C_MineBlock>,           { .channel = 1, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::C_PlaceBlock>,          { .channel = 1, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::C_PlaceEntity>,         { .channel = 1, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::C_RemoveEntity>,        { .channel = 1, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::C_SendChatMessage>,     { .channel = 0, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::C_SendConsoleCommand>,  { .channel = 0, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::C_ToggleFlashlight>,    { .channel = 0, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::C_UpdatePlayerInputs>,  { .channel = 1, .flags = Nz::ENetPacketFlag_Unreliable } }
		});
	}

	ClientSessionHandler::ClientSessionHandler(NetworkSession* session, Nz::ApplicationBase& app, ConfigFile& config, Nz::EnttWorld& world, ClientBlockLibrary& blockLibrary) :
	SessionHandler(session),
	m_app(app),
	m_world(world),
	m_blockLibrary(blockLibrary),
	m_config(config),
	m_ownPlayerIndex(InvalidPlayerIndex),
	m_scriptingContext(app),
	m_lastInputIndex(0),
	m_rootEnvironmentId(InvalidEnvironment)
	{
		NAZARA_USE_ANONYMOUS_NAMESPACE

		SetupHandlerTable(this);
		SetupAttributeTable(s_packetAttributes);

		m_scriptingContext.RegisterLibrary<BaseScriptingLibrary>();
		m_scriptingContext.RegisterLibrary<MathScriptingLibrary>();
		m_scriptingContext.RegisterLibrary<ClientAssetScriptingLibrary>(m_app);
		m_scriptingContext.LoadDirectory("scripts/libraries");
		m_scriptingContext.LoadDirectory("scripts/assets");

		m_entityRegistry.RegisterClassLibrary<ClientChunkClassLibrary>(m_app, config, m_blockLibrary);
		m_entityRegistry.RegisterClassLibrary<ClientEntityClassLibrary>(m_app);

		auto& entityScriptingLibrary = m_scriptingContext.RegisterLibrary<ClientEntityScriptingLibrary>(m_entityRegistry);
		m_scriptingContext.RegisterLibrary<ClientScriptingLibrary>(m_app, config, *this, entityScriptingLibrary);

		LoadScripts();
	}

	ClientSessionHandler::~ClientSessionHandler()
	{
		for (auto& entityDataOpt : m_entities)
		{
			if (entityDataOpt)
			{
				ClassInstanceComponent::TriggerDestructionCallback(entityDataOpt->entity);
				entityDataOpt->entity.destroy();
			}
		}
	}

	const Nz::Node* ClientSessionHandler::GetEnvironmentNode(Packets::Helper::EnvironmentId environmentIndex) const
	{
		if (environmentIndex >= m_environments.size() || !m_environments[environmentIndex])
			return nullptr;

		return m_environments[environmentIndex]->rootEntity.try_get<Nz::NodeComponent>();
	}

	Packets::Helper::EnvironmentId ClientSessionHandler::GetParentEnvironmentId(Packets::Helper::EnvironmentId environmentId) const
	{
		const EnvironmentData::ChildData* childData = std::get_if<EnvironmentData::ChildData>(&m_environments[environmentId]->specData);
		if (!childData)
			return InvalidEnvironment;

		NazaraAssert(childData->parentEnvironment < m_environments.size() && m_environments[childData->parentEnvironment]);
		return childData->parentEnvironment;
	}

	void ClientSessionHandler::HandlePacket(Packets::S_AuthResponse&& authResponse)
	{
		if (authResponse.authResult.IsOk())
			m_ownPlayerIndex = authResponse.ownPlayerIndex;

		OnAuthResponse(authResponse);
	}

	void ClientSessionHandler::HandlePacket(Packets::S_ChatMessage&& chatMessage)
	{
		if (chatMessage.playerIndex)
		{
			if (chatMessage.playerIndex >= m_players.size())
			{
				spdlog::error("ChatMessage with unknown player index {}", *chatMessage.playerIndex);
				return;
			}

			OnPlayerChatMessage(chatMessage.message, *m_players[*chatMessage.playerIndex]);
		}
		else
			OnChatMessage(chatMessage.message);
	}

	void ClientSessionHandler::HandlePacket(Packets::S_ChunkCreate&& chunkCreate)
	{
		ChunkIndices indices(chunkCreate.chunkLocX, chunkCreate.chunkLocY, chunkCreate.chunkLocZ);

		assert(m_entities[chunkCreate.entityId]);
		entt::handle& entity = m_entities[chunkCreate.entityId]->entity;

		Chunk* chunk;
		if (ChunkContainerComponent* chunkContainerComponent = entity.try_get<ChunkContainerComponent>())
			chunk = &chunkContainerComponent->chunkContainer->AddChunk(indices);
		else
		{
			spdlog::error("received chunk create packet for non-chunk container entity {}", chunkCreate.entityId);
			return;
		}

		auto& chunkNetworkMap = entity.get<ChunkNetworkMapComponent>();
		chunkNetworkMap.chunkByNetworkIndex.emplace(chunkCreate.chunkId, chunk);
		chunkNetworkMap.chunkNetworkIndices.emplace(chunk, chunkCreate.chunkId);
	}

	void ClientSessionHandler::HandlePacket(Packets::S_ChunkDestroy&& chunkDestroy)
	{
		assert(m_entities[chunkDestroy.entityId]);
		entt::handle& entity = m_entities[chunkDestroy.entityId]->entity;
		auto& chunkNetworkMap = entity.get<ChunkNetworkMapComponent>();

		auto it = chunkNetworkMap.chunkByNetworkIndex.find(chunkDestroy.chunkId);

		Chunk* chunk = it->second;
		chunk->GetContainer().RemoveChunk(chunk->GetIndices());

		chunkNetworkMap.chunkNetworkIndices.erase(chunk);
		chunkNetworkMap.chunkByNetworkIndex.erase(it);

		m_pendingChunkReset.erase(chunkDestroy.chunkId);
	}

	void ClientSessionHandler::HandlePacket(Packets::S_ChunkReset&& chunkReset)
	{
		assert(m_entities[chunkReset.entityId]);
		entt::handle& entity = m_entities[chunkReset.entityId]->entity;
		auto& chunkNetworkMap = entity.get<ChunkNetworkMapComponent>();

		Chunk* chunk = Nz::Retrieve(chunkNetworkMap.chunkByNetworkIndex, chunkReset.chunkId);
		if (!chunk)
		{
			spdlog::error("ChunkReset handler: unknown chunk {}", chunkReset.chunkId);
			return;
		}

		ChunkWriteLock lock(chunk, std::defer_lock);

		if (lock.TryLock())
		{
			if (!chunkReset.content.empty())
			{
				chunk->Reset([&](BlockIndex* blocks)
				{
					for (BlockIndex blockContent : chunkReset.content)
						*blocks++ = blockContent;
				});
			}
			else
				chunk->ClearContent();
		}
		else
			m_pendingChunkReset[chunkReset.chunkId] = std::move(chunkReset);
	}

	void ClientSessionHandler::HandlePacket(Packets::S_ChunkUpdate&& chunkUpdate)
	{
		assert(m_entities[chunkUpdate.entityId]);
		entt::handle& entity = m_entities[chunkUpdate.entityId]->entity;
		auto& chunkNetworkMap = entity.get<ChunkNetworkMapComponent>();

		Chunk* chunk = Nz::Retrieve(chunkNetworkMap.chunkByNetworkIndex, chunkUpdate.chunkId);

		if (auto it = m_pendingChunkReset.find(chunkUpdate.chunkId); it != m_pendingChunkReset.end())
		{
			// Apply update to pending chunk reset
			Packets::S_ChunkReset& pendingChunkReset = it.value();
			if (pendingChunkReset.content.empty())
				pendingChunkReset.content.resize(chunk->GetBlockCount(), EmptyBlockIndex);

			for (auto&& [blockPos, blockIndex] : chunkUpdate.updates)
				pendingChunkReset.content[chunk->GetBlockLocalIndex({ blockPos.x, blockPos.y, blockPos.z })] = Nz::SafeCast<BlockIndex>(blockIndex);
		}
		else
		{
			ChunkWriteLock lock(chunk);
			chunk->BeginBatchUpdate();

			for (auto&& [blockPos, blockIndex] : chunkUpdate.updates)
				chunk->UpdateBlock({ blockPos.x, blockPos.y, blockPos.z }, Nz::SafeCast<BlockIndex>(blockIndex));

			chunk->EndBatchUpdate();
		}
	}

	void ClientSessionHandler::HandlePacket(Packets::S_ConsoleOutput&& consoleOutput)
	{
		OnConsoleOutput(consoleOutput.color, consoleOutput.output);
	}

	void ClientSessionHandler::HandlePacket(Packets::S_DebugDrawLineList&& debugDrawLineList)
	{
		OnDebugDrawLineList(debugDrawLineList);
	}

	void ClientSessionHandler::HandlePacket(Packets::S_EntitiesCreation&& entitiesCreation)
	{
		for (auto&& entityData : entitiesCreation.entities)
			HandleEntityCreation(std::move(entityData));
	}

	void ClientSessionHandler::HandlePacket(Packets::S_EntitiesDelete&& entitiesDelete)
	{
		for (auto entityId : entitiesDelete.entities)
		{
			NazaraAssert(entityId < m_entities.size() && m_entities[entityId]);
			EntityData& entityData = *m_entities[entityId];
			Packets::Helper::EnvironmentId environmentIndex = entityData.environmentIndex;
			assert(m_environments[environmentIndex]);
			EnvironmentData& environmentData = *m_environments[environmentIndex];
			environmentData.entities.Reset(entityId);

			if (m_playerControlledEntity == entityData.entity)
				OnControlledEntityChanged({});

			ClassInstanceComponent::TriggerDestructionCallback(entityData.entity);
			entityData.entity.destroy();
			m_entities[entityId].reset();
			spdlog::info("Deleted entity {} from environment {}", entityId, environmentIndex);
		}
	}

	void ClientSessionHandler::HandlePacket(Packets::S_EntitiesStateUpdate&& stateUpdate)
	{
		for (auto& entityStates : stateUpdate.entities)
		{
			NazaraAssert(entityStates.entityId < m_entities.size() && m_entities[entityStates.entityId]);
			EntityData& entityData = *m_entities[entityStates.entityId];

			if (NetworkInterpolationComponent* movementInterpolation = entityData.entity.try_get<NetworkInterpolationComponent>())
				movementInterpolation->PushMovement(stateUpdate.tickIndex, entityStates.newStates.position, entityStates.newStates.rotation);
			else if (Nz::RigidBody3DComponent* rigidBody = entityData.entity.try_get<Nz::RigidBody3DComponent>())
			{
				// physics is in global space
				EnvironmentData& envData = *m_environments[entityData.environmentIndex];
				auto& rootNode = envData.rootEntity.get<Nz::NodeComponent>();
				Nz::Vector3f globalPos = rootNode.ToGlobalPosition(entityStates.newStates.position);
				Nz::Quaternionf globalRot = rootNode.ToGlobalRotation(entityStates.newStates.rotation);

				rigidBody->TeleportTo(globalPos, globalRot);
			}
			else
			{
				auto& entityNode = entityData.entity.get<Nz::NodeComponent>();
				entityNode.SetTransform(entityStates.newStates.position, entityStates.newStates.rotation);
			}
		}

		if (stateUpdate.controlledCharacter)
			OnControlledEntityStateUpdate(stateUpdate.lastInputIndex, *stateUpdate.controlledCharacter);
	}

	void ClientSessionHandler::HandlePacket(Packets::S_EntityDistributionUpdate&& distributionUpdate)
	{
		NazaraAssert(distributionUpdate.sourceEntity < m_entities.size() && m_entities[distributionUpdate.sourceEntity]);
		EntityData& sourceEntityData = *m_entities[distributionUpdate.sourceEntity];

		auto* sourceEntityDistribution = sourceEntityData.entity.try_get<DistributionComponent>();
		if (!sourceEntityDistribution)
		{
			spdlog::error("Received a connection update for entity {} which has no distribution component (is the entity correctly initialized?)", distributionUpdate.sourceEntity);
			return;
		}

		if (distributionUpdate.sourceEntityPort >= sourceEntityDistribution->GetOutputCount())
		{
			spdlog::error("Received a connection update for entity {} on output port {} but it only got {} port(s) (is the entity correctly initialized?)", distributionUpdate.sourceEntity, distributionUpdate.sourceEntityPort, sourceEntityDistribution->GetOutputCount());
			return;
		}

		if (distributionUpdate.targetEntity != Nz::MaxValue<Packets::Helper::EntityId>())
		{
			NazaraAssert(distributionUpdate.targetEntity < m_entities.size() && m_entities[distributionUpdate.targetEntity]);
			EntityData& targetEntityData = *m_entities[distributionUpdate.targetEntity];

			auto* targetEntityDistribution = targetEntityData.entity.try_get<DistributionComponent>();
			if (!targetEntityDistribution)
			{
				spdlog::error("Received a connection update targeting entity {} which has no distribution component (is the entity correctly initialized?)", distributionUpdate.targetEntity);
				return;
			}

			if (distributionUpdate.targetEntityPort >= targetEntityDistribution->GetInputCount())
			{
				spdlog::error("Received a connection update targeting entity {} on input port {} but it only got {} port(s) (is the entity correctly initialized?)", distributionUpdate.targetEntity, distributionUpdate.targetEntityPort, sourceEntityDistribution->GetInputCount());
				return;
			}

			DistributionComponent::Connect(sourceEntityData.entity, *sourceEntityDistribution, targetEntityData.entity, *targetEntityDistribution, distributionUpdate.sourceEntityPort, distributionUpdate.targetEntityPort);
		}
		else
			DistributionComponent::DisconnectOutput(sourceEntityData.entity, distributionUpdate.sourceEntityPort);
	}

	void ClientSessionHandler::HandlePacket(Packets::S_EntityEnvironmentUpdate&& environmentUpdate)
	{
		NazaraAssert(environmentUpdate.entity < m_entities.size() && m_entities[environmentUpdate.entity]);
		EntityData& entityData = *m_entities[environmentUpdate.entity];
		spdlog::info("Entity {} moved to environment #{} to environment #{}", environmentUpdate.entity, entityData.environmentIndex, environmentUpdate.newEnvironmentId);

		NazaraAssert(entityData.environmentIndex < m_environments.size() && m_environments[entityData.environmentIndex]);
		auto& oldEnvironment = *m_environments[entityData.environmentIndex];
		oldEnvironment.entities.Reset(environmentUpdate.entity);

		NazaraAssert(environmentUpdate.newEnvironmentId < m_environments.size() && m_environments[environmentUpdate.newEnvironmentId]);
		auto& newEnvironment = *m_environments[environmentUpdate.newEnvironmentId];
		newEnvironment.entities.UnboundedSet(environmentUpdate.entity);

		auto& entityNode = entityData.entity.get<Nz::NodeComponent>();
		entityNode.SetParent(newEnvironment.rootEntity, true);

		auto& entityEnv = entityData.entity.get<EnvironmentComponent>();
		entityEnv.environmentIndex = environmentUpdate.newEnvironmentId;

		entityData.environmentIndex = environmentUpdate.newEnvironmentId;
		if (NetworkInterpolationComponent* movementInterpolation = entityData.entity.try_get<NetworkInterpolationComponent>())
			movementInterpolation->UpdateRoot(oldEnvironment.rootEntity.get<Nz::NodeComponent>(), newEnvironment.rootEntity.get<Nz::NodeComponent>());

		// If this entity owns an environment, update it as well
		if (auto it = m_entityToOwnedEnvironment.find(environmentUpdate.entity); it != m_entityToOwnedEnvironment.end())
		{
			NazaraAssert(it->second < m_environments.size() && m_environments[it->second]);
			auto& environment = *m_environments[it->second];
			NazaraAssert(std::holds_alternative<EnvironmentData::ChildData>(environment.specData));
			auto& childData = std::get<EnvironmentData::ChildData>(environment.specData);
			childData.parentEnvironment = environmentUpdate.newEnvironmentId;

			// This environment could contain the controlled entity, check for it
			for (std::size_t entityIndex : environment.entities.IterBits())
			{
				assert(entityIndex < m_entities.size() && m_entities[entityIndex]);
				EntityData& entityData = *m_entities[entityIndex];
				if (entityData.entity == m_playerControlledEntity)
				{
					HandleControlledEntityEnvironmentSwitch(environmentUpdate.newEnvironmentId);
					break;
				}
			}
		}

		// Update root environment when controlled entity moves
		if (entityData.entity == m_playerControlledEntity)
			HandleControlledEntityEnvironmentSwitch(environmentUpdate.newEnvironmentId);
	}

	void ClientSessionHandler::HandlePacket(Packets::S_EntityProcedureCall&& procedureCall)
	{
		NazaraAssert(procedureCall.entity < m_entities.size() && m_entities[procedureCall.entity]);
		EntityData& entityData = *m_entities[procedureCall.entity];

		auto& classInstance = entityData.entity.get<ClassInstanceComponent>();
		const auto& clientRpc = classInstance.GetClass()->GetClientRpc(procedureCall.rpcIndex);
		if (clientRpc.onCalled)
			clientRpc.onCalled(entityData.entity);
		else
			spdlog::warn("client rpc {} has been triggered but has no callback", clientRpc.name);
	}

	void ClientSessionHandler::HandlePacket(Packets::S_EntityPropertiesUpdate&& propertyUpdate)
	{
		NazaraAssert(propertyUpdate.entity < m_entities.size() && m_entities[propertyUpdate.entity]);
		EntityData& entityData = *m_entities[propertyUpdate.entity];

		auto& classInstance = entityData.entity.get<ClassInstanceComponent>();
		for (auto& propertyData : propertyUpdate.properties)
			classInstance.UpdateProperty(propertyData.index, std::move(propertyData.value));
	}

	void ClientSessionHandler::HandlePacket(Packets::S_EnvironmentCreate&& envCreate)
	{
		if (envCreate.id >= m_environments.size())
			m_environments.resize(envCreate.id + 1);

		auto& environment = m_environments[envCreate.id].emplace();

		environment.rootEntity = m_world.CreateEntity();
		auto& rootNode = environment.rootEntity.emplace<Nz::NodeComponent>();

		std::visit(Nz::Overloaded
		{
			[&](Packets::S_EnvironmentCreate::ChildEnvironment& childEnvironment)
			{
				spdlog::info("Created child environment #{} (owned by {})", envCreate.id, childEnvironment.ownerEntity);
				NazaraAssert(childEnvironment.ownerEntity < m_entities.size() && m_entities[childEnvironment.ownerEntity]);
				EntityData& ownerEntity = *m_entities[childEnvironment.ownerEntity];

				auto& ownerNode = ownerEntity.entity.get<Nz::NodeComponent>();
				rootNode.SetParent(ownerNode);

				environment.specData = EnvironmentData::ChildData{ childEnvironment.ownerEntity, ownerEntity.environmentIndex };

				m_entityToOwnedEnvironment.insert_or_assign(childEnvironment.ownerEntity, envCreate.id);
			},
			[&](Packets::S_EnvironmentCreate::RootEnvironment& rootEnvironment)
			{
				spdlog::info("Created root environment #{} (at {};{};{})", envCreate.id, rootEnvironment.indices.x, rootEnvironment.indices.y, rootEnvironment.indices.z);

				auto& rootData = environment.specData.emplace<EnvironmentData::RootData>();
				rootData.indices = rootEnvironment.indices;

				Nz::Vector3i32 rootIndices = Nz::Vector3i32::Zero();
				if (m_rootEnvironmentId != InvalidEnvironment)
				{
					NazaraAssert(m_rootEnvironmentId < m_environments.size() && m_environments[m_rootEnvironmentId]);
					NazaraAssert(std::holds_alternative<EnvironmentData::RootData>(m_environments[m_rootEnvironmentId]->specData));
					rootIndices = std::get<EnvironmentData::RootData>(m_environments[m_rootEnvironmentId]->specData).indices;
				}
				else
				{
					m_rootEnvironmentId = envCreate.id;
					rootIndices = rootEnvironment.indices;
				}

				Nz::Vector3f cellTranslation = Nz::Vector3f(rootEnvironment.indices - rootIndices) * Constants::SpaceCellSize;
				rootNode.SetPosition(cellTranslation);
			}
		},
		envCreate.environmentData);

		for (auto&& entityData : envCreate.entities)
			HandleEntityCreation(std::move(entityData));
	}

	void ClientSessionHandler::HandlePacket(Packets::S_EnvironmentDestroy&& envDestroy)
	{
		spdlog::info("Destroyed environment #{}", envDestroy.id);
		NazaraAssert(envDestroy.id < m_environments.size() && m_environments[envDestroy.id]);

		for (std::size_t entityIndex : m_environments[envDestroy.id]->entities.IterBits())
		{
			assert(m_entities[entityIndex]);
			EntityData& entityData = *m_entities[entityIndex];
			ClassInstanceComponent::TriggerDestructionCallback(entityData.entity);
			entityData.entity.destroy();

			m_entityToOwnedEnvironment.erase(entityIndex);
			m_entities[entityIndex].reset();
		}

		if (EnvironmentData::ChildData* childData = std::get_if<EnvironmentData::ChildData>(&m_environments[envDestroy.id]->specData))
			m_entityToOwnedEnvironment.erase(childData->ownerEntityId);

		m_environments[envDestroy.id].reset();
		if (m_rootEnvironmentId == envDestroy.id)
			m_rootEnvironmentId = InvalidEnvironment;
	}

	void ClientSessionHandler::HandlePacket(Packets::S_EnvironmentsUpdateOwner&& envOwnerUpdate)
	{
		for (const auto& ownerUpdate : envOwnerUpdate.ownerUpdates)
		{
			spdlog::info("Environment #{} changed owned to {}", ownerUpdate.environment, ownerUpdate.newOwner);

			Nz::Node* ownerNode = nullptr;
			if (ownerUpdate.newOwner != Nz::MaxValue<Packets::Helper::EntityId>())
			{
				NazaraAssert(m_entities[ownerUpdate.newOwner]);
				EntityData& ownerEntity = *m_entities[ownerUpdate.newOwner];
				ownerNode = &ownerEntity.entity.get<Nz::NodeComponent>();
			}

			NazaraAssert(ownerUpdate.environment < m_environments.size() && m_environments[ownerUpdate.environment]);
			auto& envData = *m_environments[ownerUpdate.environment];
			envData.rootEntity.get<Nz::NodeComponent>().SetParent(ownerNode);
		}
	}

	void ClientSessionHandler::HandlePacket(Packets::S_GameData&& gameData)
	{
		m_lastTickIndex = gameData.tickIndex;
		for (auto& playerData : gameData.players)
		{
			if (playerData.index >= m_players.size())
				m_players.resize(playerData.index + 1);

			auto& playerInfo = m_players[playerData.index].emplace();
			playerInfo.nickname = std::move(playerData.nickname).Str();
			playerInfo.isAuthenticated = playerData.isAuthenticated;
		}

		OnPlayerListUpdated();
	}

	void ClientSessionHandler::HandlePacket(Packets::S_NetworkStrings&& networkStrings)
	{
		GetSession()->GetStringStore().FillStore(networkStrings.startId, std::move(networkStrings.strings));
	}

	void ClientSessionHandler::HandlePacket(Packets::S_PilotShip&& pilotShip)
	{
		assert(m_entities[pilotShip.shipEntity]);
		entt::handle& entity = m_entities[pilotShip.shipEntity]->entity;
		entt::handle& exteriorEntity = m_entities[pilotShip.shipExteriorEntity]->entity;

		OnControlledShip(entity, exteriorEntity, pilotShip.referenceRotation);
	}

	void ClientSessionHandler::HandlePacket(Packets::S_PilotShipFinish&& pilotShipFinish)
	{
		OnControlledShipFinished();
	}

	void ClientSessionHandler::HandlePacket(Packets::S_PlayerJoin&& playerJoin)
	{
		if (playerJoin.index >= m_players.size())
			m_players.resize(playerJoin.index + 1);

		auto& playerInfo = m_players[playerJoin.index].emplace();
		playerInfo.nickname = std::move(playerJoin.nickname).Str();
		playerInfo.isAuthenticated = playerJoin.isAuthenticated;

		OnPlayerJoined(playerInfo);
		OnPlayerListUpdated();
	}

	void ClientSessionHandler::HandlePacket(Packets::S_PlayerLeave&& playerLeave)
	{
		if (playerLeave.index >= m_players.size() || !m_players[playerLeave.index])
		{
			spdlog::error("PlayerLeave with unknown player index {}", playerLeave.index);
			return;
		}

		OnPlayerLeave(*m_players[playerLeave.index]);

		m_players[playerLeave.index].reset();

		OnPlayerListUpdated();
	}

	void ClientSessionHandler::HandlePacket(Packets::S_PlayerNameUpdate&& playerNameUpdate)
	{
		if (playerNameUpdate.index >= m_players.size() || !m_players[playerNameUpdate.index])
		{
			spdlog::error("PlayerNameUpdate with unknown player index {}", playerNameUpdate.index);
			return;
		}

		auto& playerInfo = *m_players[playerNameUpdate.index];

		OnPlayerNameUpdate(playerInfo, playerNameUpdate.newNickname);
		OnPlayerListUpdated();

		playerInfo.nickname = std::move(playerNameUpdate.newNickname).Str();
		if (playerInfo.textSprite)
			playerInfo.textSprite->Update(Nz::SimpleTextDrawer::Draw(playerInfo.nickname, 48, Nz::TextStyle_Regular, (playerInfo.isAuthenticated) ? Nz::Color::White() : Nz::Color::Gray()), 0.01f);
	}

	void ClientSessionHandler::LoadScripts(bool isReloading)
	{
		if (!isReloading)
		{
			m_scriptingContext.LoadDirectory("scripts/entities");
			return;
		}

		entt::registry* reg = &m_world.GetRegistry();
		m_entityRegistry.Refresh(std::span(&reg, 1), [this]
		{
			LoadScripts(false);
		});
	}

	void ClientSessionHandler::Update()
	{
		for (auto it = m_pendingChunkReset.begin(); it != m_pendingChunkReset.end();)
		{
			Packets::Helper::ChunkId chunkId = it.key();
			const Packets::S_ChunkReset& chunkReset = it.value();

			assert(m_entities[chunkReset.entityId]);
			entt::handle& entity = m_entities[chunkReset.entityId]->entity;
			auto& chunkNetworkMap = entity.get<ChunkNetworkMapComponent>();

			Chunk* chunk = Nz::Retrieve(chunkNetworkMap.chunkByNetworkIndex, chunkReset.chunkId);
			if (!chunk)
			{
				spdlog::error("ChunkReset handler (pending): unknown chunk {}", chunkReset.chunkId);
				it = m_pendingChunkReset.erase(it);
				continue;
			}

			ChunkWriteLock lock(chunk, std::defer_lock);

			if (!lock.TryLock())
			{
				++it;
				continue;
			}

			if (!chunkReset.content.empty())
			{
				chunk->Reset([&](BlockIndex* blocks)
				{
					for (BlockIndex blockContent : chunkReset.content)
						*blocks++ = blockContent;
				});
			}
			else
				chunk->ClearContent();

			it = m_pendingChunkReset.erase(it);
		}
	}

	void ClientSessionHandler::HandleControlledEntityEnvironmentSwitch(Packets::Helper::EnvironmentId newEnvironmentId)
	{
		Packets::Helper::EnvironmentId rootEnvironmentId = GetRootEnvironmentId(newEnvironmentId);
		if (m_rootEnvironmentId != rootEnvironmentId)
			UpdateRootEnvironment(rootEnvironmentId);
	}

	void ClientSessionHandler::HandleEntityCreation(Packets::Helper::EntityData&& entityData)
	{
		entt::handle entity = m_world.CreateEntity();

		if (entityData.entityId >= m_entities.size())
			m_entities.resize(entityData.entityId + 1);

		assert(!m_entities[entityData.entityId]);
		m_entities[entityData.entityId] = EntityData{
			.environmentIndex = entityData.environmentId,
			.entity = entity
		};

		assert(m_environments[entityData.environmentId]);
		auto& environment = *m_environments[entityData.environmentId];
		environment.entities.UnboundedSet(entityData.entityId);

		// Create logical entity
		auto& entityNode = entity.emplace<Nz::NodeComponent>(entityData.initialStates.position, entityData.initialStates.rotation);
		entityNode.SetParent(environment.rootEntity);

		auto& entityEnv = entity.emplace<EnvironmentComponent>();
		entityEnv.environmentIndex = entityData.environmentId;

		auto& entityNetId = entity.emplace<ClientEntityNetworkIndex>();
		entityNetId.networkIndex = entityData.entityId;

		std::string entityClassName = GetSession()->GetStringStore().GetString(entityData.entityClass);
		if (std::shared_ptr<const EntityClass> entityClass = m_entityRegistry.FindClass(entityClassName))
		{
			auto& entityInstance = entity.emplace<ClassInstanceComponent>(entityClass);

			std::size_t networkedPropertyIndex = 0;
			for (Nz::UInt32 i = 0; i < entityClass->GetPropertyCount(); ++i)
			{
				if (entityClass->GetProperty(i).isNetworked)
					entityInstance.UpdateProperty(i, std::move(entityData.properties[networkedPropertyIndex++]));
			}

			entityClass->InitAndActivateEntity(entity);
		}
		else
			spdlog::error("unknown entity class {}", entityClassName);

		if (entityData.playerControlled)
		{
			SetupEntity(entity, std::move(entityData.playerControlled.value()));

			// Ensure our root environment is the one containing this entity
			if (entityData.playerControlled->controllingPlayerId == m_ownPlayerIndex)
				HandleControlledEntityEnvironmentSwitch(entityData.environmentId);
		}

		// TEMP
		if (PlanetComponent* planetComponent = entity.try_get<PlanetComponent>())
			environment.gravityController = planetComponent->planet.get();
		else if (ShipComponent* shipComponent = entity.try_get<ShipComponent>())
			environment.gravityController = shipComponent->ship.get();

		spdlog::info("Created entity {} in environment {} ({})", entityData.entityId, entityData.environmentId, entityClassName);

		// Since we make use of parenting for environments, we need to make replication happen in global space
		if (Nz::RigidBody3DComponent* rigidBody = entity.try_get<Nz::RigidBody3DComponent>())
		{
			switch (rigidBody->GetReplicationMode())
			{
				case Nz::PhysicsReplication3D::Local:
					rigidBody->SetReplicationMode(Nz::PhysicsReplication3D::Global);
					break;

				case Nz::PhysicsReplication3D::LocalOnce:
					rigidBody->SetReplicationMode(Nz::PhysicsReplication3D::GlobalOnce);
					break;

				case Nz::PhysicsReplication3D::Custom:
				case Nz::PhysicsReplication3D::CustomOnce:
				case Nz::PhysicsReplication3D::Global:
				case Nz::PhysicsReplication3D::GlobalOnce:
				case Nz::PhysicsReplication3D::None:
					break;
			}
		}
	}

	void ClientSessionHandler::SetupEntity(entt::handle entity, Packets::Helper::PlayerControlledData&& entityData)
	{
		auto collider = std::make_shared<Nz::CapsuleCollider3D>(Constants::PlayerCapsuleHeight, Constants::PlayerColliderRadius);

		Nz::RigidBody3D::DynamicSettings physSettings(collider, 0.f);
		physSettings.objectLayer = Constants::ObjectLayerPlayer;

		entity.emplace<Nz::RigidBody3DComponent>(physSettings, Nz::PhysicsReplication3D::None);

		// Player assets (model, anims, sounds)
		// FIXME: This doesn't belong here
		if (!m_playerAssets)
		{
			m_playerAssets = std::make_shared<PlayerAssets>();

			auto& fs = m_app.GetComponent<Nz::FilesystemAppComponent>();
			auto& assetLibrary = m_app.GetComponent<ClientAssetLibraryAppComponent>();

			Nz::ModelParams modelParams;
			modelParams.loadMaterials = false;
			modelParams.mesh.vertexDeclaration = Nz::VertexDeclaration::Get(Nz::VertexLayout::XYZ_Normal_UV_Tangent_Skinning);
			modelParams.meshCallback = [&](const std::shared_ptr<Nz::Mesh>& mesh) -> Nz::Result<void, Nz::ResourceLoadingError>
			{
				if (!mesh->IsAnimable())
					return Nz::Err(Nz::ResourceLoadingError::Unrecognized);

				m_playerAssets->referenceSkeleton = std::move(*mesh->GetSkeleton());
				return Nz::Ok();
			};

			modelParams.mesh.vertexOffset = Nz::Vector3f(0.f, -0.826f, 0.f);
			modelParams.mesh.vertexRotation = Nz::Quaternionf(Nz::TurnAnglef(0.5f), Nz::Vector3f::Up());
			modelParams.mesh.vertexScale = Nz::Vector3f(1.f / 10.f);

			m_playerAssets->model = fs.Load<Nz::Model>("CookedAssets/Models/Player/Idle.fbx", modelParams);
			if (m_playerAssets->model)
			{
				assert(m_playerAssets->referenceSkeleton.IsValid());

				Nz::AnimationParams animParams;
				animParams.skeleton = &m_playerAssets->referenceSkeleton;

				animParams.jointOffset = modelParams.mesh.vertexOffset;
				animParams.jointRotation = modelParams.mesh.vertexRotation;
				animParams.jointScale = modelParams.mesh.vertexScale;

				m_playerAssets->model->SetMaterial(0, assetLibrary.GetMaterialInstance("PlayerMaterial"));

				m_playerAssets->idleAnimation = fs.Load<Nz::Animation>("CookedAssets/Models/Player/Idle.fbx", animParams);
				m_playerAssets->runningAnimation = fs.Load<Nz::Animation>("CookedAssets/Models/Player/Running.fbx", animParams);
				m_playerAssets->walkingAnimation = fs.Load<Nz::Animation>("CookedAssets/Models/Player/Walking.fbx", animParams);
			}
			else
			{
				// Fallback
				std::shared_ptr<Nz::Mesh> mesh = Nz::Mesh::Build(collider->GenerateDebugMesh());

				std::shared_ptr<Nz::MaterialInstance> colliderMat = Nz::MaterialInstance::Instantiate(Nz::MaterialType::Basic);
				colliderMat->SetValueProperty("BaseColor", Nz::Color::Green());
				colliderMat->UpdatePassesStates([](Nz::RenderStates& states)
				{
					states.primitiveMode = Nz::PrimitiveMode::LineList;
					return true;
				});

				std::shared_ptr<Nz::GraphicalMesh> colliderGraphicalMesh = Nz::GraphicalMesh::BuildFromMesh(*mesh);

				m_playerAssets->model = std::make_shared<Nz::Model>(colliderGraphicalMesh);
				for (std::size_t i = 0; i < m_playerAssets->model->GetSubmeshCount(); ++i)
					m_playerAssets->model->SetMaterial(i, colliderMat);
			}

			// Sounds
			Nz::SoundBufferParams soundParams;
			soundParams.mixToMono = true;

			fs.IterateOnDirectory("CookedAssets/Sounds/Footsteps", [&](std::string_view filename, const Nz::VirtualDirectory::Entry& entry)
			{
				const Nz::VirtualDirectory::FileEntry* fileEntry = std::get_if<Nz::VirtualDirectory::FileEntry>(&entry);
				if (!fileEntry)
					return;

				std::size_t index = filename.find_last_of('_');
				NazaraAssert(index != std::string::npos);

				std::string_view surfaceType = filename.substr(0, index);
				auto it = s_surfaceTypeFromString.find(surfaceType);
				NazaraAssert(it != s_surfaceTypeFromString.end());

				std::shared_ptr<Nz::SoundBuffer> footstepSound = Nz::SoundBuffer::LoadFromStream(*fileEntry->stream, soundParams);
				if (footstepSound)
					m_playerAssets->footstepSounds[it->second].push_back(std::move(footstepSound));
			});
		}

		Nz::UInt32 playerRenderMask = (entityData.controllingPlayerId == m_ownPlayerIndex) ? Constants::RenderMaskLocalPlayer : Constants::RenderMaskOtherPlayers;
		Nz::UInt32 playerNameRenderMask = (entityData.controllingPlayerId == m_ownPlayerIndex) ? Constants::RenderMaskLocalPlayerName : Constants::RenderMaskOtherPlayersName;

		auto& gfx = entity.emplace<Nz::GraphicsComponent>();
		gfx.AttachRenderable(m_playerAssets->model, playerRenderMask);

		// Skeleton & animations
		std::shared_ptr<Nz::Skeleton> skeleton = std::make_shared<Nz::Skeleton>(m_playerAssets->referenceSkeleton);

		auto& skeletonComponent = entity.emplace<Nz::SkeletonComponent>(skeleton);

		entity.emplace<AnimationComponent>(skeleton, std::make_shared<PlayerAnimationController>(m_blockLibrary, entity, m_playerAssets));

		// Floating name
		std::shared_ptr<Nz::TextSprite> textSprite = std::make_shared<Nz::TextSprite>(Nz::MaterialInstance::Instantiate(Nz::MaterialType::Basic, Nz::MaterialInstancePreset::ReverseZ | Nz::MaterialInstancePreset::AlphaBlended));

		PlayerInfo* playerInfo = FetchPlayerInfo(entityData.controllingPlayerId);
		if (playerInfo)
			textSprite->Update(Nz::SimpleTextDrawer::Draw(playerInfo->nickname, 48, Nz::TextStyle_Regular, (playerInfo->isAuthenticated) ? Nz::Color::White() : Nz::Color::Gray()), 0.01f);
		else
			textSprite->Update(Nz::SimpleTextDrawer::Draw("<disconnected>", 48, Nz::TextStyle_Regular, Nz::Color::Gray()), 0.01f);

		entt::handle frontTextEntity = m_world.CreateEntity();
		{
			auto& textNode = frontTextEntity.emplace<Nz::NodeComponent>();
			textNode.SetParent(entity);
			textNode.SetPosition({ -textSprite->GetAABB().width * 0.5f, 1.5f, 0.f });

			frontTextEntity.emplace<Nz::GraphicsComponent>(textSprite, playerNameRenderMask);
		}
		entity.get_or_emplace<EntityOwnerComponent>().Register(frontTextEntity);

		entt::handle backTextEntity = m_world.CreateEntity();
		{
			auto& textNode = backTextEntity.emplace<Nz::NodeComponent>();
			textNode.SetParent(entity);
			textNode.SetPosition({ textSprite->GetAABB().width * 0.5f, 1.5f, 0.f });
			textNode.SetRotation(Nz::EulerAnglesf(0.f, Nz::TurnAnglef(0.5f), 0.f));

			backTextEntity.emplace<Nz::GraphicsComponent>(textSprite, playerNameRenderMask);
		}
		entity.get_or_emplace<EntityOwnerComponent>().Register(backTextEntity);

		if (entityData.controllingPlayerId == m_ownPlayerIndex)
		{
			m_playerControlledEntity = entity;
			OnControlledEntityChanged(entity);
		}
		else
			entity.emplace<NetworkInterpolationComponent>(m_lastTickIndex);

		if (playerInfo)
			playerInfo->textSprite = std::move(textSprite);
	}

	void ClientSessionHandler::UpdateRootEnvironment(Packets::Helper::EnvironmentId environmentId)
	{
		NazaraAssert(environmentId < m_environments.size() && m_environments[environmentId]);
		NazaraAssert(std::holds_alternative<EnvironmentData::RootData>(m_environments[environmentId]->specData));
		Nz::Vector3i32 rootIndices = std::get<EnvironmentData::RootData>(m_environments[environmentId]->specData).indices;

		for (auto& envOpt : m_environments)
		{
			if (!envOpt)
				continue;

			auto& envData = *envOpt;

			EnvironmentData::RootData* rootData = std::get_if<EnvironmentData::RootData>(&envData.specData);
			if (!rootData)
				continue;

			Nz::Vector3f cellTranslation = Nz::Vector3f(rootData->indices - rootIndices) * Constants::SpaceCellSize;

			auto& rootNode = envData.rootEntity.get<Nz::NodeComponent>();
			rootNode.SetPosition(cellTranslation);

			// We need to teleport dynamic rigid bodies as well (as NodeComponent receive their position from them)
			for (std::size_t entityIndex : envData.entities.IterBits())
			{
				assert(entityIndex < m_entities.size() && m_entities[entityIndex]);
				EntityData& entityData = *m_entities[entityIndex];

				if (auto* entityRigidBody = entityData.entity.try_get<Nz::RigidBody3DComponent>())
				{
					auto& entityNode = entityData.entity.get<Nz::NodeComponent>();
					if (!entityRigidBody->IsStatic()) //< static entities are already teleported when their node component is updated
						entityRigidBody->TeleportTo(entityNode.GetGlobalPosition(), entityNode.GetGlobalRotation());
				}
			}
		}

		m_rootEnvironmentId = environmentId;
	}
}
