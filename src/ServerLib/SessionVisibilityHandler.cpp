// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#include <ServerLib/SessionVisibilityHandler.hpp>
#include <CommonLib/CharacterController.hpp>
#include <CommonLib/ChunkContainer.hpp>
#include <CommonLib/ChunkLock.hpp>
#include <CommonLib/EntityClass.hpp>
#include <CommonLib/NetworkSession.hpp>
#include <CommonLib/Components/ChunkContainerComponent.hpp>
#include <CommonLib/Components/ClassInstanceComponent.hpp>
#include <CommonLib/Utility/SpaceTransformations.hpp>
#include <Nazara/Core/Components/NodeComponent.hpp>
#include <NazaraUtils/Algorithm.hpp>
#include <spdlog/spdlog.h>

namespace tsom
{
	bool SessionVisibilityHandler::CreateChildEnvironment(ServerEnvironment& environment, entt::handle environmentOwner)
	{
		if (auto it = std::find(m_destroyedEnvironments.begin(), m_destroyedEnvironments.end(), &environment); it != m_destroyedEnvironments.end())
		{
			// Environment exists, resurrect it and check if its owner has changed
			EnvironmentId envId = Nz::Retrieve(m_environmentIndices, &environment);
			EnvironmentData& envData = m_environments[envId];
			NazaraAssert(std::holds_alternative<ChildEnvironmentData>(envData.envData));

			if (std::get<ChildEnvironmentData>(envData.envData).owner != environmentOwner)
			{
				if (auto it = std::find_if(m_environmentOwnerUpdates.begin(), m_environmentOwnerUpdates.end(), [&](const auto& update) { return update.environment == &environment; }); it != m_environmentOwnerUpdates.end())
					it->newOwner = environmentOwner;
				else
				{
					m_environmentOwnerUpdates.push_back({
						.environment = &environment,
						.newOwner = environmentOwner
					});
				}
			}

			m_destroyedEnvironments.erase(it);
			return false;
		}
		else
		{
			// Give an index to the environment before sending it as it may be required for some calls such as UpdateEntityEnvironment
			std::size_t envIndex = m_freeEnvironmentIds.FindFirst();
			if (envIndex == m_freeEnvironmentIds.npos)
			{
				envIndex = m_freeEnvironmentIds.GetSize();
				m_freeEnvironmentIds.Resize(envIndex + FreeNetworkIdGrowRate, true);
			}

			m_freeEnvironmentIds.Set(envIndex, false);

			EnvironmentId envId = Nz::SafeCast<EnvironmentId>(envIndex);

			NazaraAssert(!m_environmentIndices.contains(&environment));
			m_environmentIndices[&environment] = envId;

			if (envIndex >= m_environments.size())
				m_environments.resize(envIndex + 1);

			m_environments[envIndex].environment = &environment;
			m_environments[envIndex].isVisible = false;
			m_environments[envIndex].envData = ChildEnvironmentData{ environmentOwner };

			NazaraAssert(std::find_if(m_createdEnvironments.begin(), m_createdEnvironments.end(), [&](const EnvironmentCreationData& envCreation) { return envCreation.environment == &environment; }) == m_createdEnvironments.end());
			m_createdEnvironments.push_back({
				.environment = &environment,
				.environmentId = envId,
				.envData = m_environments[envIndex].envData
			});

			return true;
		}
	}

	bool SessionVisibilityHandler::CreateChunk(entt::handle entity, Chunk& chunk)
	{
		NazaraAssert(m_chunkNetworkMaps.contains(entity));
		auto& chunkNetworkIndices = m_chunkNetworkMaps[entity];

		ChunkIndices chunkIndices = chunk.GetIndices();

		// Check if this chunk was marked for destruction
		if (auto it = chunkNetworkIndices.find(chunkIndices); it != chunkNetworkIndices.end())
		{
			// Chunk still exists, resurrect it
			m_newlyHiddenChunk.UnboundedReset(it->second);
			return false;
		}
		else
		{
			// Client is not aware of this chunk
			std::size_t chunkIndex = m_freeChunkIds.FindFirst();
			if (chunkIndex == m_freeChunkIds.npos)
			{
				chunkIndex = m_freeChunkIds.GetSize();
				m_freeChunkIds.Resize(chunkIndex + FreeChunkIdGrowRate, true);
			}

			m_freeChunkIds.Set(chunkIndex, false);
			m_newlyVisibleChunk.UnboundedSet(chunkIndex);

			NazaraAssert(!chunkNetworkIndices.contains(chunkIndices));
			chunkNetworkIndices.emplace(chunkIndices, Nz::SafeCaster(chunkIndex));

			if (chunkIndex >= m_visibleChunks.size())
				m_visibleChunks.resize(chunkIndex + 1);

			ChunkData& chunkData = m_visibleChunks[chunkIndex];
			chunkData.chunk = &chunk;
			chunkData.chunkUpdatePacket.chunkId = Nz::SafeCast<ChunkId>(chunkIndex);
			chunkData.entityOwner = entity;

			m_rebuildOrderedChunkList = true;
			return true;
		}
	}

	void SessionVisibilityHandler::CreateEntity(entt::handle entity, CreateEntityData entityData)
	{
		NazaraAssert(!m_entityIndices.contains(entity));

		NazaraAssert(!m_deletedEntities.contains(entity)); //< resurrecting entities shouldn't be possible

		if (entity.any_of<ChunkContainerComponent>())
		{
			NazaraAssert(!m_chunkNetworkMaps.contains(entity));
			m_chunkNetworkMaps.emplace(entity, ChunkNetworkMap{});
		}

		// If the environment is still pending creation, add it to the creation packet
		auto it = std::find_if(m_createdEnvironments.begin(), m_createdEnvironments.end(), [&](const EnvironmentCreationData& envCreation) { return envCreation.environment == entityData.environment; });
		if (it != m_createdEnvironments.end())
		{
			EnvironmentCreationData& creationData = *it;
			creationData.createdEntities.emplace(entity, std::move(entityData));
		}
		else
			m_createdEntities.emplace(entity, std::move(entityData));
	}

	bool SessionVisibilityHandler::CreateRootEnvironment(ServerEnvironment& environment, const Nz::Vector3i32& environmentIndices)
	{
		if (auto it = std::find(m_destroyedEnvironments.begin(), m_destroyedEnvironments.end(), &environment); it != m_destroyedEnvironments.end())
		{
			// Environment exists, resurrect it
			EnvironmentId envId = Nz::Retrieve(m_environmentIndices, &environment);
			EnvironmentData& envData = m_environments[envId];
			NazaraAssert(std::holds_alternative<RootEnvironmentData>(envData.envData));
			NazaraAssert(std::get<RootEnvironmentData>(envData.envData).indices == environmentIndices);

			m_destroyedEnvironments.erase(it);
			return false;
		}
		else
		{
			// Give an index to the environment before sending it as it may be required for some calls such as UpdateEntityEnvironment
			std::size_t envIndex = m_freeEnvironmentIds.FindFirst();
			if (envIndex == m_freeEnvironmentIds.npos)
			{
				envIndex = m_freeEnvironmentIds.GetSize();
				m_freeEnvironmentIds.Resize(envIndex + FreeNetworkIdGrowRate, true);
			}

			m_freeEnvironmentIds.Set(envIndex, false);

			EnvironmentId envId = Nz::SafeCast<EnvironmentId>(envIndex);

			NazaraAssert(!m_environmentIndices.contains(&environment));
			m_environmentIndices[&environment] = envId;

			if (envIndex >= m_environments.size())
				m_environments.resize(envIndex + 1);

			m_environments[envIndex].environment = &environment;
			m_environments[envIndex].isVisible = false;
			m_environments[envIndex].envData = RootEnvironmentData{ environmentIndices };

			NazaraAssert(std::find_if(m_createdEnvironments.begin(), m_createdEnvironments.end(), [&](const EnvironmentCreationData& envCreation) { return envCreation.environment == &environment; }) == m_createdEnvironments.end());
			m_createdEnvironments.push_back({
				.environment = &environment,
				.environmentId = envId,
				.envData = m_environments[envIndex].envData
			});

			return true;
		}
	}

	void SessionVisibilityHandler::DestroyChunk(entt::handle entity, Chunk& chunk)
	{
		assert(m_chunkNetworkMaps.contains(entity));
		auto& chunkNetworkIndices = m_chunkNetworkMaps[entity];

		ChunkIndices chunkIndices = chunk.GetIndices();

		std::size_t chunkIndex = Nz::Retrieve(chunkNetworkIndices, chunkIndices);

		// Is this a newly visible chunk not sent to the client?
		if (m_newlyVisibleChunk.Test(chunkIndex))
		{
			// Cancel chunk creation
			m_freeChunkIds.Set(chunkIndex, true);
			m_newlyVisibleChunk.Reset(chunkIndex);
			chunkNetworkIndices.erase(chunkIndices);

			ChunkData& chunkData = m_visibleChunks[chunkIndex];
			chunkData.chunk = nullptr;
			chunkData.entityOwner = entt::handle{};
			chunkData.onBlockUpdatedSlot.Disconnect(); //< shouldn't be connected yet
			chunkData.onResetSlot.Disconnect(); //< shouldn't be connected yet
		}
		else
			m_newlyHiddenChunk.UnboundedSet(chunkIndex);
	}

	void SessionVisibilityHandler::DestroyEntity(entt::handle entity)
	{
		assert(!m_deletedEntities.contains(entity));

		// Does the entity already exists on the client?
		if (auto entityIt = m_createdEntities.find(entity); entityIt != m_createdEntities.end())
		{
			// Nope, cancel its creation
			m_createdEntities.erase(entityIt);
			HandleEntityDestruction(entity);
		}
		else
		{
			bool found = false;
			for (EnvironmentCreationData& creationData : m_createdEnvironments)
			{
				entityIt = creationData.createdEntities.find(entity);
				if (entityIt != creationData.createdEntities.end())
				{
					creationData.createdEntities.erase(entityIt);
					found = true;
					break;
				}
			}

			if (!found)
			{
				// Schedule deletion
				NazaraAssert(m_entityIndices.contains(entity));
				m_deletedEntities.emplace(entity);
			}
		}
	}

	void SessionVisibilityHandler::DestroyEnvironment(ServerEnvironment& environment)
	{
		if (auto it = std::find_if(m_createdEnvironments.begin(), m_createdEnvironments.end(), [&](const EnvironmentCreationData& transform) { return transform.environment == &environment; }); it != m_createdEnvironments.end())
		{
			// Environment wasn't sent yet but it was given an ID, reset it
			EnvironmentId envId = it->environmentId;

			auto& visibleEnvironment = m_environments[envId];
			visibleEnvironment.environment = nullptr;
			visibleEnvironment.isVisible = false;
			visibleEnvironment.envData = std::monostate{};
			visibleEnvironment.entities.Clear();

			m_environmentIndices.erase(it->environment);

			m_freeEnvironmentIds.Set(envId, true);

			m_createdEnvironments.erase(it);
		}
		else
		{
			assert(std::find(m_destroyedEnvironments.begin(), m_destroyedEnvironments.end(), &environment) == m_destroyedEnvironments.end());
			m_destroyedEnvironments.push_back(&environment);
		}
	}

	void SessionVisibilityHandler::Dispatch(Nz::UInt16 tickIndex)
	{
		DispatchEntitiesDeletion(tickIndex);
		DispatchEntitiesCreation(tickIndex);
		DispatchEnvironments(tickIndex);
		DispatchEntitiesUpdate(tickIndex);
		DispatchChunks(tickIndex);
	}

	bool SessionVisibilityHandler::IsEntityCreated(entt::handle entity) const
	{
		if (m_entityIndices.contains(entity))
			return true;

		if (m_createdEntities.contains(entity))
			return true;

		for (const EnvironmentCreationData& envCreationData : m_createdEnvironments)
		{
			if (envCreationData.createdEntities.contains(entity))
				return true;
		}

		return false;
	}

	void SessionVisibilityHandler::UpdateEntityEnvironment(ServerEnvironment& newEnvironment, entt::handle oldEntity, entt::handle newEntity)
	{
		auto it = m_entityIndices.find(oldEntity);
		if (it == m_entityIndices.end())
		{
			// Entity not created yet, update its environment
			if (auto createdIt = m_createdEntities.find(oldEntity); createdIt != m_createdEntities.end())
			{
				CreateEntityData& createEntityData = createdIt.value();
				createEntityData.environment = &newEnvironment;

				// Check if target environment has been created yet
				auto it = std::find_if(m_createdEnvironments.begin(), m_createdEnvironments.end(), [&](const EnvironmentCreationData& envCreation) { return envCreation.environment == &newEnvironment; });
				if (it != m_createdEnvironments.end())
				{
					EnvironmentCreationData& creationData = *it;
					creationData.createdEntities.emplace(newEntity, std::move(createEntityData));
				}
				else
					m_createdEntities.emplace(newEntity, std::move(createEntityData));

				m_createdEntities.erase(createdIt);
			}
			else
			{
				// Entity is part of a yet to be created environment
				bool found = false;
				for (EnvironmentCreationData& oldEnvCreationData : m_createdEnvironments)
				{
					auto entityIt = oldEnvCreationData.createdEntities.find(oldEntity);
					if (entityIt != oldEnvCreationData.createdEntities.end())
					{
						CreateEntityData& createEntityData = entityIt.value();
						createEntityData.environment = &newEnvironment;

						// Found the entity, move it to the new environment (which may not be created too)
						auto it = std::find_if(m_createdEnvironments.begin(), m_createdEnvironments.end(), [&](const EnvironmentCreationData& envCreation) { return envCreation.environment == &newEnvironment; });
						if (it != m_createdEnvironments.end())
						{
							EnvironmentCreationData& newEnvCreationData = *it;
							newEnvCreationData.createdEntities.emplace(newEntity, std::move(createEntityData));
						}
						else
							m_createdEntities.emplace(newEntity, std::move(createEntityData));

						found = true;
						break;
					}
				}

				NazaraAssertMsg(found, "entity moved but not found in any environment");
			}
			return;
		}

		// Don't remove from created entities as client will need it to update its environment
		// TODO: Create entity directly in the right environment if it wasn't send yet
		m_deletedEntities.erase(oldEntity);
		if (m_movingEntities.erase(oldEntity) > 0)
			m_movingEntities.insert(newEntity);

		// Property update
		if (auto it = m_propertyUpdatedEntities.find(oldEntity); it != m_propertyUpdatedEntities.end())
		{
			m_propertyUpdatedEntities[newEntity] = it->second;
			m_propertyUpdatedEntities.erase(it);
		}

		// RPCs
		if (auto it = m_triggeredEntitiesRpc.find(oldEntity); it != m_triggeredEntitiesRpc.end())
		{
			m_triggeredEntitiesRpc[newEntity] = std::move(it.value());
			m_triggeredEntitiesRpc.erase(it);
		}

		// Entity indices
		EntityId entityIndex = it.value();
		m_entityIndices.erase(it);
		m_entityIndices.emplace(newEntity, entityIndex);

		// Switch entity to new environment
		auto& entityData = m_visibleEntities[entityIndex];

		auto& previousEnv = m_environments[entityData.envIndex];
		previousEnv.entities.Reset(entityIndex);

		EnvironmentId newEnvIndex = Nz::Retrieve(m_environmentIndices, &newEnvironment);

		// Update entityData to the new handle/environment pair
		entityData.entity = newEntity;
		entityData.envIndex = newEnvIndex;

		auto& newEnv = m_environments[newEnvIndex];
		newEnv.entities.UnboundedSet(entityIndex);

		auto envUpdateIt = std::find_if(m_environmentUpdates.begin(), m_environmentUpdates.end(), [&](const EnvironmentUpdate& envUpdate) { return envUpdate.newEntity == oldEntity; });
		if (envUpdateIt != m_environmentUpdates.end())
		{
			// Don't update envUpdateIt->oldEnvironment as it's used to check if the packet has to be sent immediatly
			envUpdateIt->newEntity = newEntity;
			envUpdateIt->newEnvironment = &newEnvironment;
		}
		else
			m_environmentUpdates.push_back({ newEntity, previousEnv.environment, &newEnvironment });
	}

	void SessionVisibilityHandler::DispatchChunks(Nz::UInt16 tickIndex)
	{
		std::unique_lock lock(m_chunkBitsetsMutex);

		for (std::size_t chunkIndex : m_newlyHiddenChunk.IterBits())
		{
			ChunkData& visibleChunk = m_visibleChunks[chunkIndex];
			assert(visibleChunk.chunk);

			assert(m_chunkNetworkMaps.contains(visibleChunk.entityOwner));
			auto& chunkNetworkIndices = m_chunkNetworkMaps[visibleChunk.entityOwner];

			EntityId entityIndex = Nz::Retrieve(m_entityIndices, visibleChunk.entityOwner);
			EnvironmentId envIndex = m_visibleEntities[entityIndex].envIndex;

			// Handle chunk liberation only when dispatching to prevent chunk index reuse if resurrection happens
			chunkNetworkIndices.erase(visibleChunk.chunk->GetIndices());
			m_freeChunkIds.Set(chunkIndex);

			m_resetChunk.UnboundedReset(chunkIndex);
			m_updatedChunk.UnboundedReset(chunkIndex);
			m_rebuildOrderedChunkList = true;

			Packets::S_ChunkDestroy chunkDestroyPacket;
			chunkDestroyPacket.chunkId = Nz::SafeCast<ChunkId>(chunkIndex);
			chunkDestroyPacket.entityId = entityIndex;
			chunkDestroyPacket.tickIndex = tickIndex;

			m_networkSession->SendPacket(chunkDestroyPacket);

			visibleChunk.chunk = nullptr;
			visibleChunk.entityOwner = entt::handle{};
			visibleChunk.onBlockUpdatedSlot.Disconnect();
			visibleChunk.onResetSlot.Disconnect();
		}
		m_newlyHiddenChunk.Clear();

		if (m_newlyVisibleChunk.GetSize() > 0)
			DispatchChunkCreation(tickIndex);

		if (m_resetChunk.GetSize() > 0)
			DispatchChunkReset(tickIndex);

		for (std::size_t chunkIndex : m_updatedChunk.IterBits())
		{
			ChunkData& visibleChunk = m_visibleChunks[chunkIndex];
			m_networkSession->SendPacket(visibleChunk.chunkUpdatePacket);
			visibleChunk.chunkUpdatePacket.updates.clear();
		}
		m_updatedChunk.Clear();
	}

	void SessionVisibilityHandler::DispatchChunkCreation(Nz::UInt16 tickIndex)
	{
		for (std::size_t chunkIndex : m_newlyVisibleChunk.IterBits())
		{
			ChunkData& visibleChunk = m_visibleChunks[chunkIndex];

			// Connect update signal on dispatch to prevent updates made during the same tick to be sent as update
			visibleChunk.chunkUpdatePacket.entityId = Nz::Retrieve(m_entityIndices, visibleChunk.entityOwner);

			visibleChunk.onBlockUpdatedSlot.Connect(visibleChunk.chunk->OnBlockUpdated, [this, chunkIndex]([[maybe_unused]] Chunk* chunk, const Nz::Vector3ui& indices, BlockIndex /*oldBlock*/, BlockIndex newBlock, std::size_t /*prevLayerIndex*/, std::size_t /*newLayerIndex*/)
			{
				m_updatedChunk.UnboundedSet(chunkIndex);

				ChunkData& visibleChunk = m_visibleChunks[chunkIndex];
				assert(visibleChunk.chunk == chunk);

				// Chunk content has been reset or wasn't already sent
				if (m_resetChunk.UnboundedTest(chunkIndex))
					return;

				auto comp = [](Packets::S_ChunkUpdate::BlockUpdate& blockUpdate, const Nz::Vector3ui& indices)
				{
					return Nz::Vector3ui(blockUpdate.voxelLoc.x, blockUpdate.voxelLoc.y, blockUpdate.voxelLoc.z) < indices;
				};

				auto it = std::lower_bound(visibleChunk.chunkUpdatePacket.updates.begin(), visibleChunk.chunkUpdatePacket.updates.end(), indices, comp);
				if (it == visibleChunk.chunkUpdatePacket.updates.end() || Nz::Vector3ui(it->voxelLoc.x, it->voxelLoc.y, it->voxelLoc.z) != indices)
				{
					visibleChunk.chunkUpdatePacket.updates.insert(it, {
						Packets::Helper::VoxelLocation{ Nz::SafeCast<Nz::UInt8>(indices.x), Nz::SafeCast<Nz::UInt8>(indices.y), Nz::SafeCast<Nz::UInt8>(indices.z) },
						Nz::SafeCast<Nz::UInt8>(newBlock)
					});
				}
				else
					it->newContent = Nz::SafeCast<Nz::UInt8>(newBlock);
			});

			visibleChunk.onClearSlot.Connect(visibleChunk.chunk->OnClear, [this, chunkIndex](Chunk*, Nz::UInt32 /*previousActiveLayerMask*/)
			{
				std::unique_lock lock(m_chunkBitsetsMutex);
				m_resetChunk.UnboundedSet(chunkIndex);
				m_updatedChunk.UnboundedReset(chunkIndex); //< in case chunk was modified and then reset before being sent
				m_rebuildOrderedChunkList = true;
			});

			visibleChunk.onResetSlot.Connect(visibleChunk.chunk->OnReset, [this, chunkIndex](Chunk*, Nz::UInt32 /*activeLayerMask*/)
			{
				std::unique_lock lock(m_chunkBitsetsMutex);
				m_resetChunk.UnboundedSet(chunkIndex);
				m_updatedChunk.UnboundedReset(chunkIndex); //< in case chunk was modified and then reset before being sent
				m_rebuildOrderedChunkList = true;
			});

			// Register chunk to environment
			EntityId entityIndex = Nz::Retrieve(m_entityIndices, visibleChunk.entityOwner);

			ChunkIndices chunkLocation = visibleChunk.chunk->GetIndices();
			Nz::Vector3ui chunkSize = visibleChunk.chunk->GetSize();

			Packets::S_ChunkCreate chunkCreatePacket;
			chunkCreatePacket.chunkId = Nz::SafeCast<ChunkId>(chunkIndex);
			chunkCreatePacket.chunkLocX = chunkLocation.x;
			chunkCreatePacket.chunkLocY = chunkLocation.y;
			chunkCreatePacket.chunkLocZ = chunkLocation.z;
			chunkCreatePacket.chunkSizeX = chunkSize.x;
			chunkCreatePacket.chunkSizeY = chunkSize.y;
			chunkCreatePacket.chunkSizeZ = chunkSize.z;
			chunkCreatePacket.cellSize = visibleChunk.chunk->GetBlockSize();
			chunkCreatePacket.entityId = entityIndex;
			chunkCreatePacket.tickIndex = tickIndex;

			m_networkSession->SendPacket(chunkCreatePacket);

			m_newlyVisibleChunk.UnboundedReset(chunkIndex);
			m_resetChunk.UnboundedSet(chunkIndex);
			m_rebuildOrderedChunkList = true;
		}
		m_newlyVisibleChunk.Clear();
	}

	void SessionVisibilityHandler::DispatchChunkReset(Nz::UInt16 tickIndex)
	{
		if (m_rebuildOrderedChunkList)
		{
			m_orderedChunkList.clear();
			for (std::size_t chunkIndex : m_resetChunk.IterBits())
			{
				EntityId entityId = Nz::Retrieve(m_entityIndices, m_visibleChunks[chunkIndex].entityOwner);
				const Nz::Vector3i32& rootIndices = GetRootEnvironmentIndices(GetRootEnvironmentId(m_visibleEntities[entityId].envIndex));

				const Nz::NodeComponent& entityNode = m_visibleChunks[chunkIndex].entityOwner.get<const Nz::NodeComponent>();

				const Chunk* chunk = m_visibleChunks[chunkIndex].chunk;
				Nz::Vector3f chunkPosition = chunk->GetContainer().GetChunkPosition(chunk->GetIndices());
				m_orderedChunkList.push_back(ChunkWithPos{
					.chunkIndex = chunkIndex,
					.chunkCenter = SpaceTransformations::ToGlobalCoordinates(rootIndices, entityNode.ToGlobalPosition(chunkPosition + Nz::Vector3f(chunk->GetSize()) * chunk->GetBlockSize())),
					.ownerId = entityId
				});
			}

			m_rebuildOrderedChunkList = false;
		}

		if (m_controlledEntity)
		{
			// Sort chunks based on distance to reference position (closers chunks get sent in priority)
			Nz::Vector3f referencePosition = m_controlledEntity.get<Nz::NodeComponent>().GetGlobalPosition();
			EntityId controlledEntityId = Nz::Retrieve(m_entityIndices, m_controlledEntity);
			const Nz::Vector3i32& rootIndices = GetRootEnvironmentIndices(GetRootEnvironmentId(m_visibleEntities[controlledEntityId].envIndex));

			Nz::Vector3d globalReferencePosition = SpaceTransformations::ToGlobalCoordinates(rootIndices, referencePosition);

			std::sort(m_orderedChunkList.begin(), m_orderedChunkList.end(), [&](const ChunkWithPos& chunkA, const ChunkWithPos& chunkB)
			{
				// Sort descending because we pop in reverse
				return chunkA.chunkCenter.SquaredDistance(globalReferencePosition) > chunkB.chunkCenter.SquaredDistance(globalReferencePosition);
			});
		}

		while (!m_orderedChunkList.empty())
		{
			ChunkWithPos chunk = m_orderedChunkList.back();
			m_orderedChunkList.pop_back();
			m_resetChunk.UnboundedReset(chunk.chunkIndex);

			ChunkData& visibleChunk = m_visibleChunks[chunk.chunkIndex];

			ChunkIndices chunkLocation = visibleChunk.chunk->GetIndices();
			Nz::Vector3ui chunkSize = visibleChunk.chunk->GetSize();

			Packets::S_ChunkReset chunkResetPacket;
			chunkResetPacket.chunkId = Nz::SafeCast<ChunkId>(chunk.chunkIndex);
			chunkResetPacket.entityId = chunk.ownerId;
			chunkResetPacket.tickIndex = tickIndex;

			//ChunkReadLock chunkReadLock(visibleChunk.chunk);
			// FIXME: A read lock would be necessary but may cause deadlock (due to chunk being locked and waited on)
			// This will be replaced by generation-based chunks, avoiding most locks

			if (visibleChunk.chunk->HasContent())
			{
				unsigned int blockCount = chunkSize.x * chunkSize.y * chunkSize.z;
				chunkResetPacket.content.resize(blockCount);

				const BlockIndex* chunkContent = visibleChunk.chunk->GetContent();
				std::memcpy(chunkResetPacket.content.data(), chunkContent, blockCount * sizeof(BlockIndex));

				(*m_activeChunkUpdates)++;
				m_networkSession->SendPacket(chunkResetPacket, [chunkLocation, chunkUpdateCount = m_activeChunkUpdates]
				{
					assert(*chunkUpdateCount > 0);
					(*chunkUpdateCount)--;
				});

				// Limit the number of concurrent chunks sent through the network (TODO: Limit by bandwidth instead of packet)
				if (!IsDevVersion() && *m_activeChunkUpdates >= MaxConcurrentChunkUpdate)
					return;
			}
			else
			{
				// Empty chunks are free in comparison
				m_networkSession->SendPacket(chunkResetPacket);
			}
		}

		// If we get there, we didn't hit the concurrent chunk limit, we can clear the chunk bitset
		NazaraAssert(m_resetChunk.TestNone());
		m_resetChunk.Clear();
	}

	void SessionVisibilityHandler::DispatchEntitiesCreation(Nz::UInt16 tickIndex)
	{
		if (m_createdEntities.empty())
			return;

		Packets::S_EntitiesCreation creationPacket;
		creationPacket.tickIndex = tickIndex;

		for (auto it = m_createdEntities.begin(); it != m_createdEntities.end(); ++it)
			HandleEntityCreation(creationPacket.entities, it.key(), std::move(it.value()));
		m_createdEntities.clear();

		m_networkSession->SendPacket(creationPacket);
	}

	void SessionVisibilityHandler::DispatchEntitiesDeletion(Nz::UInt16 tickIndex)
	{
		if (m_deletedEntities.empty())
			return;

		Packets::S_EntitiesDelete deletePacket;
		deletePacket.tickIndex = tickIndex;

		for (const entt::handle& handle : m_deletedEntities)
		{
			Nz::UInt32 entityId = Nz::Retrieve(m_entityIndices, handle);
			deletePacket.entities.push_back(entityId);

			auto& entityEnv = m_environments[m_visibleEntities[entityId].envIndex];
			entityEnv.entities.Reset(entityId);

			m_freeEntityIds.Set(entityId, true);
			m_visibleEntities[entityId].entity = entt::handle{};
			m_visibleEntities[entityId].envIndex = Nz::MaxValue();

			m_entityIndices.erase(handle);

			auto it = std::find_if(m_environmentUpdates.begin(), m_environmentUpdates.end(), [&](const EnvironmentUpdate& environmentUpdate)
			{
				return environmentUpdate.newEntity == handle;
			});
			if (it != m_environmentUpdates.end())
				m_environmentUpdates.erase(it);

			HandleEntityDestruction(handle);
		}

		m_networkSession->SendPacket(deletePacket);
		m_deletedEntities.clear();
	}

	void SessionVisibilityHandler::DispatchEntitiesDistribution(Nz::UInt16 tickIndex)
	{
		if (m_connectionUpdatedEntities.empty())
			return;

		Packets::S_EntityDistributionUpdate distributionUpdatePacket;
		distributionUpdatePacket.tickIndex = tickIndex;

		for (auto&& [entity, connectionData] : m_connectionUpdatedEntities)
		{
			EntityId outputEntityIndex = Nz::Retrieve(m_entityIndices, entity);
			for (const auto& connection : connectionData.connections)
			{
				EntityId inputEntityIndex = (connection.targetEntity) ? Nz::Retrieve(m_entityIndices, connection.targetEntity) : Nz::MaxValue();

				distributionUpdatePacket.sourceEntity = outputEntityIndex;
				distributionUpdatePacket.sourceEntityPort = connection.outputIndex;
				distributionUpdatePacket.targetEntity = inputEntityIndex;
				distributionUpdatePacket.targetEntityPort = connection.inputIndex;

				m_networkSession->SendPacket(distributionUpdatePacket);
			}
		}
		m_connectionUpdatedEntities.clear();
	}

	void SessionVisibilityHandler::DispatchEntitiesEnvironmentUpdate(Nz::UInt16 tickIndex)
	{
		for (auto it = m_environmentUpdates.begin(); it != m_environmentUpdates.end();)
		{
			const EnvironmentUpdate& envUpdate = *it;

			EnvironmentId envIndex = Nz::Retrieve(m_environmentIndices, envUpdate.newEnvironment);

			// Environment may not exist yet client-side, defer packet sending
			// TODO: Defer to the end of the network tick instead of the next network tick
			if (!m_environments[envIndex].isVisible)
			{
				++it;
				continue;
			}

			EntityId entityIndex = Nz::Retrieve(m_entityIndices, envUpdate.newEntity);

			Packets::S_EntityEnvironmentUpdate envUpdatePacket;
			envUpdatePacket.tickIndex = tickIndex;
			envUpdatePacket.entity = entityIndex;
			envUpdatePacket.newEnvironmentId = envIndex;

			m_networkSession->SendPacket(envUpdatePacket);

			it = m_environmentUpdates.erase(it);
		}
	}

	void SessionVisibilityHandler::DispatchEntitiesProperties(Nz::UInt16 tickIndex)
	{
		if (m_propertyUpdatedEntities.empty())
			return;

		for (auto it = m_propertyUpdatedEntities.begin(); it != m_propertyUpdatedEntities.end(); ++it)
		{
			EntityId entityIndex = Nz::Retrieve(m_entityIndices, it.key());

			auto& propertyData = it.value();

			Nz::UInt32 propertyBits = propertyData.propertiesMask;

			Packets::S_EntityPropertiesUpdate propertyUpdatePacket;
			propertyUpdatePacket.entity = entityIndex;
			propertyUpdatePacket.tickIndex = tickIndex;
			propertyUpdatePacket.properties.reserve(Nz::CountBits(propertyBits));

			std::size_t valueIndex = 0;
			while (Nz::UInt32 propertyIndex = Nz::FindFirstBit(propertyBits))
			{
				propertyIndex--; //< FFB returns 0 if no bit was found

				auto& packetPropertyData = propertyUpdatePacket.properties.emplace_back();
				packetPropertyData.index = propertyIndex;
				packetPropertyData.value = std::move(propertyData.values[valueIndex]);

				propertyBits = Nz::ClearBit(propertyBits, propertyIndex);
				valueIndex++;
			}

			m_networkSession->SendPacket(propertyUpdatePacket);
		}
		m_propertyUpdatedEntities.clear();
	}

	void SessionVisibilityHandler::DispatchEntitiesRpcs(Nz::UInt16 tickIndex)
	{
		if (m_triggeredEntitiesRpc.empty())
			return;

		for (auto&& [entity, rpcIndices] : m_triggeredEntitiesRpc)
		{
			EntityId entityIndex = Nz::Retrieve(m_entityIndices, entity);

			for (Nz::UInt32 rpcIndex : rpcIndices)
			{
				Packets::S_EntityProcedureCall procedureCallPacket;
				procedureCallPacket.entity = entityIndex;
				procedureCallPacket.rpcIndex = rpcIndex;
				procedureCallPacket.tickIndex = tickIndex;

				m_networkSession->SendPacket(procedureCallPacket);
			}
		}

		m_triggeredEntitiesRpc.clear();
	}

	void SessionVisibilityHandler::DispatchEntitiesStates(Nz::UInt16 tickIndex)
	{
		Packets::S_EntitiesStateUpdate stateUpdate;
		stateUpdate.tickIndex = tickIndex;
		stateUpdate.lastInputIndex = m_lastInputIndex;

		if (m_controlledCharacter)
		{
			const Nz::EulerAnglesf& cameraRotation = m_controlledCharacter->GetCameraAngles();

			auto& controlledData = stateUpdate.controlledCharacter.emplace();
			controlledData.cameraPitch = cameraRotation.pitch;
			controlledData.cameraYaw = cameraRotation.yaw;
			controlledData.position = m_controlledCharacter->GetCharacterPosition();
			controlledData.referenceRotation = m_controlledCharacter->GetReferenceRotation();
		}

		for (const entt::handle& handle : m_movingEntities)
		{
			auto& entityData = stateUpdate.entities.emplace_back();

			auto& entityNode = handle.get<Nz::NodeComponent>();

			entityData.entityId = Nz::Retrieve(m_entityIndices, handle);

			entityData.newStates.position = entityNode.GetPosition();
			entityData.newStates.rotation = entityNode.GetRotation();
		}

		if (!stateUpdate.entities.empty() || stateUpdate.controlledCharacter.has_value())
			m_networkSession->SendPacket(stateUpdate);
	}

	void SessionVisibilityHandler::DispatchEntitiesUpdate(Nz::UInt16 tickIndex)
	{
		DispatchEntitiesEnvironmentUpdate(tickIndex);
		DispatchEntitiesProperties(tickIndex);
		DispatchEntitiesRpcs(tickIndex);
		DispatchEntitiesDistribution(tickIndex); //< may reference multiple entities
		DispatchEntitiesStates(tickIndex);

		if (m_pilotedShipUpdate)
		{
			if (m_pilotedShipUpdate->shipEntity)
			{
				if (!m_pilotedShipUpdate->shipExteriorEntity)
					m_pilotedShipUpdate->shipExteriorEntity = m_pilotedShipUpdate->shipEntity;

				Packets::S_PilotShip pilotShip;
				pilotShip.referenceRotation = m_pilotedShipUpdate->referenceRotation;
				pilotShip.shipEntity = Nz::Retrieve(m_entityIndices, m_pilotedShipUpdate->shipEntity);
				pilotShip.shipExteriorEntity = Nz::Retrieve(m_entityIndices, m_pilotedShipUpdate->shipExteriorEntity);

				m_networkSession->SendPacket(pilotShip);
			}
			else
				m_networkSession->SendPacket(Packets::S_PilotShipFinish{});

			m_pilotedShipUpdate = std::nullopt;
		}
	}

	void SessionVisibilityHandler::DispatchEnvironments(Nz::UInt16 tickIndex)
	{
		if (!m_destroyedEnvironments.empty())
		{
			for (ServerEnvironment* environment : m_destroyedEnvironments)
			{
				EnvironmentId envId = Nz::Retrieve(m_environmentIndices, environment);

				m_freeEnvironmentIds.Set(envId, true);

				auto& environmentData = m_environments[envId];
				for (std::size_t entityIndex : environmentData.entities.IterBits())
				{
					auto& entityData = m_visibleEntities[entityIndex];
					HandleEntityDestruction(entityData.entity);

					m_createdEntities.erase(entityData.entity);
					m_deletedEntities.erase(entityData.entity);
					m_entityIndices.erase(entityData.entity);
					m_freeEntityIds.Set(entityIndex, true);

					entityData.entity = entt::handle{};
					entityData.envIndex = Nz::MaxValue();
				}
				environmentData.environment = nullptr;
				environmentData.envData = {};
				environmentData.entities.Clear();
				environmentData.isVisible = false;

				if (auto it = std::find_if(m_environmentOwnerUpdates.begin(), m_environmentOwnerUpdates.end(), [&](const auto& update) { return update.environment == environment; }); it != m_environmentOwnerUpdates.end())
					m_environmentOwnerUpdates.erase(it);

				m_environmentIndices.erase(environment);

				// Remove environment update packets
				for (auto it = m_environmentUpdates.begin(); it != m_environmentUpdates.end(); )
				{
					EnvironmentUpdate& envUpdate = *it;
					if (envUpdate.oldEnvironment == environment)
					{
						// Send the environment update packet before env destruction packet
						EntityId entityIndex = Nz::Retrieve(m_entityIndices, envUpdate.newEntity);
						EnvironmentId envIndex = Nz::Retrieve(m_environmentIndices, envUpdate.newEnvironment);

						Packets::S_EntityEnvironmentUpdate envUpdatePacket;
						envUpdatePacket.tickIndex = tickIndex;
						envUpdatePacket.entity = entityIndex;
						envUpdatePacket.newEnvironmentId = envIndex;

						m_networkSession->SendPacket(envUpdatePacket);

						it = m_environmentUpdates.erase(it);
					}
					else if (envUpdate.newEnvironment != environment)
					{
						++it;
						continue;
					}
					else
					{
						// Entity was moved on a then destroyed environment, destroy it instead
						DestroyEntity(envUpdate.newEntity);
						it = m_environmentUpdates.erase(it);
					}
				}

				Packets::S_EnvironmentDestroy destroyPacket;
				destroyPacket.id = envId;
				destroyPacket.tickIndex = tickIndex;
				m_networkSession->SendPacket(destroyPacket);
			}

			m_destroyedEnvironments.clear();
		}

		if (!m_createdEnvironments.empty())
		{
			for (EnvironmentCreationData& environmentCreationData : m_createdEnvironments)
			{
				Packets::S_EnvironmentCreate createPacket;
				createPacket.id = Nz::SafeCast<Nz::UInt8>(environmentCreationData.environmentId);
				createPacket.tickIndex = tickIndex;

				std::visit(Nz::Overloaded
				{
					[](std::monostate) { NAZARA_UNREACHABLE(); },
					[&](ChildEnvironmentData& childEnvironment)
					{
						NazaraAssert(childEnvironment.owner);
						EntityId ownerEntityIndex = Nz::Retrieve(m_entityIndices, childEnvironment.owner);
						createPacket.environmentData = Packets::S_EnvironmentCreate::ChildEnvironment{ ownerEntityIndex };
					},
					[&](RootEnvironmentData& rootEnvironment)
					{
						createPacket.environmentData = Packets::S_EnvironmentCreate::RootEnvironment{ rootEnvironment.indices };
					}
				},
				environmentCreationData.envData);

				for (auto it = environmentCreationData.createdEntities.begin(); it != environmentCreationData.createdEntities.end(); ++it)
					HandleEntityCreation(createPacket.entities, it.key(), std::move(it.value()));

				m_networkSession->SendPacket(createPacket);
				m_environments[environmentCreationData.environmentId].isVisible = true;
			}
			m_createdEnvironments.clear();
		}

		if (!m_environmentOwnerUpdates.empty())
		{
			Packets::S_EnvironmentsUpdateOwner updateOwnerPacket;
			updateOwnerPacket.tickIndex = tickIndex;

			for (EnvironmentOwnerUpdate& ownerUpdate : m_environmentOwnerUpdates)
			{
				EnvironmentId envIndex = Nz::Retrieve(m_environmentIndices, ownerUpdate.environment);
				// It's possible (with two root environment switches at the "same time") that the owner updates to the current owner, dismiss it
				/*if (m_environments[envIndex].owner == ownerUpdate.newOwner)
					continue;

				m_environments[envIndex].owner = ownerUpdate.newOwner;*/

				EntityId entityIndex = Nz::MaxValue();
				if (ownerUpdate.newOwner)
					entityIndex = Nz::Retrieve(m_entityIndices, ownerUpdate.newOwner);

				updateOwnerPacket.ownerUpdates.push_back({
					.environment = envIndex,
					.newOwner = entityIndex
				});
			}

			if (!updateOwnerPacket.ownerUpdates.empty())
				m_networkSession->SendPacket(updateOwnerPacket);

			m_environmentOwnerUpdates.clear();
		}
	}

	void SessionVisibilityHandler::HandleEntityCreation(std::vector<Packets::Helper::EntityData>& entities, entt::handle entity, CreateEntityData&& createEntityData)
	{
		NazaraAssert(entity);

		std::size_t entityIndex = m_freeEntityIds.FindFirst();
		if (entityIndex == m_freeEntityIds.npos)
		{
			entityIndex = m_freeEntityIds.GetSize();
			m_freeEntityIds.Resize(entityIndex + FreeEntityIdGrowRate, true);
		}

		m_freeEntityIds.Set(entityIndex, false);

		if (entityIndex >= m_visibleEntities.size())
			m_visibleEntities.resize(entityIndex + 1);

		EnvironmentId envIndex = Nz::Retrieve(m_environmentIndices, createEntityData.environment);

		m_visibleEntities[entityIndex].entity = entity;
		m_visibleEntities[entityIndex].envIndex = envIndex;
		m_environments[envIndex].entities.UnboundedSet(entityIndex);

		m_entityIndices[entity] = entityIndex;

		auto& entityData = entities.emplace_back();
		if (createEntityData.entityClass)
			entityData.entityClass = m_networkSession->GetStringStore().CheckStringIndex(createEntityData.entityClass->GetName());
		entityData.entityId = Nz::SafeCast<EntityId>(entityIndex);
		entityData.environmentId = envIndex;
		entityData.initialStates.position = createEntityData.initialPosition;
		entityData.initialStates.rotation = createEntityData.initialRotation;
		entityData.playerControlled = createEntityData.playerControlledData;
		entityData.properties = std::move(createEntityData.entityProperties);

		if (createEntityData.isMoving && entity != m_controlledEntity)
			m_movingEntities.emplace(entity);
	}

	void SessionVisibilityHandler::HandleEntityDestruction(entt::handle entity)
	{
		m_movingEntities.erase(entity);

		m_propertyUpdatedEntities.erase(entity);
		m_triggeredEntitiesRpc.erase(entity);

		// handle chunks owned by this entity if any
		if (auto it = m_chunkNetworkMaps.find(entity); it != m_chunkNetworkMaps.end())
		{
			std::unique_lock lock(m_chunkBitsetsMutex);

			auto& networkIndices = it->second;
			for (auto&& [chunkIndices, chunkIndex] : networkIndices)
			{
				auto& visibleChunk = m_visibleChunks[chunkIndex];
				visibleChunk.chunk = nullptr;
				visibleChunk.entityOwner = entt::handle{};
				visibleChunk.onBlockUpdatedSlot.Disconnect();
				visibleChunk.onResetSlot.Disconnect();

				m_freeChunkIds.Set(chunkIndex, true);
				m_newlyHiddenChunk.UnboundedReset(chunkIndex);
				m_newlyVisibleChunk.UnboundedReset(chunkIndex);
				m_resetChunk.UnboundedReset(chunkIndex);
				m_updatedChunk.UnboundedReset(chunkIndex);
				m_rebuildOrderedChunkList = true;
			}

			m_chunkNetworkMaps.erase(it);
		}
	}
}
