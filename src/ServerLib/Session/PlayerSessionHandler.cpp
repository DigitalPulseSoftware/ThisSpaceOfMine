// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#include <ServerLib/Session/PlayerSessionHandler.hpp>
#include <CommonLib/BlockIndex.hpp>
#include <CommonLib/CharacterController.hpp>
#include <CommonLib/ChunkEntities.hpp>
#include <CommonLib/ChunkLock.hpp>
#include <CommonLib/Direction.hpp>
#include <CommonLib/GameConstants.hpp>
#include <CommonLib/PhysicsConstants.hpp>
#include <CommonLib/Planet.hpp>
#include <CommonLib/Ship.hpp>
#include <CommonLib/Components/ChunkComponent.hpp>
#include <CommonLib/Components/ClassInstanceComponent.hpp>
#include <CommonLib/Components/DistributionComponent.hpp>
#include <CommonLib/Components/PlanetComponent.hpp>
#include <CommonLib/Components/TickComponent.hpp>
#include <CommonLib/Physics/QueryUtils.hpp>
#include <CommonLib/Utility/SignedDistanceFunctions.hpp>
#include <ServerLib/PlayerTokenAppComponent.hpp>
#include <ServerLib/ServerEnvironment.hpp>
#include <ServerLib/ServerInstance.hpp>
#include <ServerLib/ServerPlanetEnvironment.hpp>
#include <ServerLib/ServerShipEnvironment.hpp>
#include <ServerLib/Components/DatabaseComponent.hpp>
#include <ServerLib/Components/NetworkedComponent.hpp>
#include <ServerLib/Components/ServerInteractibleComponent.hpp>
#include <ServerLib/Components/ShipExteriorComponent.hpp>
#include <Nazara/Core/ApplicationBase.hpp>
#include <Nazara/Core/TaskSchedulerAppComponent.hpp>
#include <Nazara/Core/Components/NodeComponent.hpp>
#include <Nazara/Physics3D/PhysConstraint3D.hpp>
#include <Nazara/Physics3D/Systems/Physics3DSystem.hpp>
#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>
#include <charconv>
#include <numeric>

namespace tsom
{
	namespace NAZARA_ANONYMOUS_NAMESPACE
	{
		constexpr SessionHandler::SendAttributeTable s_packetAttributes = SessionHandler::BuildAttributeTable({
			{ PacketIndex<Packets::S_ChatMessage>,              { .channel = 0, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::S_ChunkCreate>,              { .channel = 1, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::S_ChunkDestroy>,             { .channel = 1, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::S_ChunkReset>,               { .channel = 1, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::S_ChunkUpdate>,              { .channel = 1, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::S_ConsoleOutput>,            { .channel = 1, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::S_DebugDrawLineList>,        { .channel = 0, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::S_EntitiesCreation>,         { .channel = 1, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::S_EntitiesDelete>,           { .channel = 1, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::S_EntitiesStateUpdate>,      { .channel = 1, .flags = Nz::ENetPacketFlag_Unreliable } },
			{ PacketIndex<Packets::S_EntityEnvironmentUpdate>,  { .channel = 1, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::S_EntityDistributionUpdate>, { .channel = 1, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::S_EntityProcedureCall>,      { .channel = 1, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::S_EntityPropertiesUpdate>,   { .channel = 1, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::S_EnvironmentCreate>,        { .channel = 1, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::S_EnvironmentDestroy>,       { .channel = 1, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::S_EnvironmentsUpdateOwner>,  { .channel = 1, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::S_GameData>,                 { .channel = 1, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::S_PilotShip>,                { .channel = 1, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::S_PilotShipFinish>,          { .channel = 1, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::S_PlayerJoin>,               { .channel = 1, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::S_PlayerLeave>,              { .channel = 1, .flags = Nz::ENetPacketFlag::Reliable } },
			{ PacketIndex<Packets::S_PlayerNameUpdate>,         { .channel = 1, .flags = Nz::ENetPacketFlag::Reliable } },
		});
	}

	PlayerSessionHandler::PlayerSessionHandler(NetworkSession* session, ServerPlayer* player) :
	SessionHandler(session),
	m_player(player)
	{
		NAZARA_USE_ANONYMOUS_NAMESPACE

		SetupHandlerTable(this);
		SetupAttributeTable(s_packetAttributes);
	}

	PlayerSessionHandler::~PlayerSessionHandler()
	{
		m_player->Destroy();
	}

	void PlayerSessionHandler::HandlePacket(Packets::C_ConnectEntities&& connectEntities)
	{
		entt::handle playerEntity = m_player->GetControlledEntityReference();
		if (!playerEntity)
			return; //< player is either dead or not spawned yet

		entt::handle sourceEntity;
		if (!m_player->GetVisibilityHandler().GetEntityByNetworkId(connectEntities.sourceEntityId, &sourceEntity))
		{
			spdlog::error("Player {} tried to connect unkown entity {}", m_player->GetNickname(), connectEntities.sourceEntityId);
			return;
		}

		entt::handle targetEntity;
		if (!m_player->GetVisibilityHandler().GetEntityByNetworkId(connectEntities.targetEntityId, &targetEntity))
		{
			spdlog::error("Player {} tried to connect unkown entity {}", m_player->GetNickname(), connectEntities.targetEntityId);
			return;
		}

		DistributionComponent* sourceDistribution = sourceEntity.try_get<DistributionComponent>();
		DistributionComponent* targetDistribution = targetEntity.try_get<DistributionComponent>();
		if (!sourceDistribution)
		{
			spdlog::error("Player {} tried to connect entity {} which has no distribution component", m_player->GetNickname(), connectEntities.sourceEntityId);
			return;
		}

		if (!targetDistribution)
		{
			spdlog::error("Player {} tried to connect entity {} which has no distribution component", m_player->GetNickname(), connectEntities.targetEntityId);
			return;
		}

		if (connectEntities.sourceEntityPort >= sourceDistribution->GetOutputCount())
		{
			spdlog::error("Player {} tried to connect entity {} on output port {} but it only has {} ports", m_player->GetNickname(), connectEntities.sourceEntityId, connectEntities.sourceEntityPort, sourceDistribution->GetOutputCount());
			return;
		}

		if (connectEntities.targetEntityPort >= targetDistribution->GetInputCount())
		{
			spdlog::error("Player {} tried to connect entity {} on input port {} but it only has {} ports", m_player->GetNickname(), connectEntities.targetEntityId, connectEntities.targetEntityPort, targetDistribution->GetOutputCount());
			return;
		}

		DistributionComponent::Connect(sourceEntity, *sourceDistribution, targetEntity, *targetDistribution, connectEntities.sourceEntityPort, connectEntities.targetEntityPort);
	}

	void PlayerSessionHandler::HandlePacket(Packets::C_EntityProcedureCall&& entityProcedureCall)
	{
		entt::handle playerEntity = m_player->GetControlledEntityReference();
		if (!playerEntity)
			return; //< player is either dead or not spawned yet

		entt::handle entity;
		if (!m_player->GetVisibilityHandler().GetEntityByNetworkId(entityProcedureCall.entity, &entity))
		{
			spdlog::warn("received RPC call on non-existent entity {}", entityProcedureCall.entity);
			return;
		}

		ClassInstanceComponent* classInstanceComponent = entity.try_get<ClassInstanceComponent>();
		if (!classInstanceComponent)
		{
			spdlog::warn("blocked RPC request on entity {} from player {}", entityProcedureCall.entity, m_player->GetNickname());
			return;
		}

		if (entityProcedureCall.rpcIndex >= classInstanceComponent->GetClass()->GetServerRpcCount())
		{
			spdlog::warn("blocked RPC request on entity {} from player {} (invalid rpc #{})", entityProcedureCall.entity, m_player->GetNickname(), *entityProcedureCall.rpcIndex);
			return;
		}

		// TODO
	}

	void PlayerSessionHandler::HandlePacket(Packets::C_ExitShipControl&& exitShipControl)
	{
		m_player->ExitPiloting();
	}

	void PlayerSessionHandler::HandlePacket(Packets::C_GrabEntity&& /*grab*/)
	{
		entt::handle playerEntity = m_player->GetControlledEntityReference();
		if (!playerEntity)
			return;

		if (m_player->HasGrabbedEntity())
		{
			m_player->Ungrab();
			return;
		}

		const auto& characterController = m_player->GetCharacterController();
		Nz::Quaternionf cameraRot = characterController->GetCameraRotation();

		struct ObjectFilter : Nz::PhysObjectLayerFilter3D
		{
			bool ShouldCollide(Nz::PhysObjectLayer3D layer) const override
			{
				return layer == Constants::ObjectLayerDynamic;
			}
		};
		ObjectFilter objectFilter;

		auto& playerNode = playerEntity.get<Nz::NodeComponent>();

		Nz::Vector3f cameraPos = characterController->GetEyePosition();

		ServerEnvironment* environment = m_player->GetControlledEntityEnvironment();

		Nz::Physics3DSystem::RaycastHit hitInfo;

		auto& physSystem = environment->GetWorld().GetSystem<Nz::Physics3DSystem>();
		if (physSystem.RaycastQueryClosest(cameraPos, cameraPos + cameraRot * Nz::Vector3f::Forward() * 10.f, &hitInfo, nullptr, &objectFilter))
		{
			if (hitInfo.hitEntity.try_get<Nz::RigidBody3DComponent>())
			{
				Nz::Vector3f localPos = cameraRot.GetConjugate() * (hitInfo.hitPosition - cameraPos);
				m_player->GrabEntity(hitInfo.hitEntity, localPos);
			}
		}
	}

	void PlayerSessionHandler::HandlePacket(Packets::C_Interact&& interact)
	{
		entt::handle playerEntity = m_player->GetControlledEntityReference();
		if (!playerEntity)
			return; //< player is either dead or not spawned yet

		entt::handle entity;
		if (!m_player->GetVisibilityHandler().GetEntityByNetworkId(interact.entityId, &entity))
			return;

		ServerInteractibleComponent* interactibleEntity = entity.try_get<ServerInteractibleComponent>();
		if (!interactibleEntity || !interactibleEntity->isEnabled)
		{
			spdlog::warn("blocked interact request on non-interactible entity {} from player {}", entt::to_integral(entity.entity()), m_player->GetNickname());
			return;
		}

		if (!interactibleEntity->onInteraction)
		{
			spdlog::warn("entity {} has no interaction callback", entt::to_integral(entity.entity()));
			return;
		}

		interactibleEntity->onInteraction(entity, m_player);
	}

	void PlayerSessionHandler::HandlePacket(Packets::C_MineBlock&& mineBlock)
	{
		entt::handle playerEntity = m_player->GetControlledEntityReference();
		if (!playerEntity)
			return; //< player is either dead or not spawned yet

		Chunk* chunk;
		if (!m_player->GetVisibilityHandler().GetChunkByNetworkId(mineBlock.chunkId, nullptr, &chunk))
			return; //< ignore

		assert(chunk);

		Nz::Vector3ui voxelLoc(mineBlock.voxelLoc.x, mineBlock.voxelLoc.y, mineBlock.voxelLoc.z);
		if (!CheckCanMineBlock(chunk, voxelLoc))
			return;

		ChunkWriteLock lock(chunk);

		chunk->SetFlags(ChunkFlag::PlayerModified | ChunkFlag::SaveToDatabase);
		chunk->UpdateBlock(voxelLoc, EmptyBlockIndex);
	}

	void PlayerSessionHandler::HandlePacket(Packets::C_PlaceBlock&& placeBlock)
	{
		entt::handle playerEntity = m_player->GetControlledEntityReference();
		if (!playerEntity)
			return; //< player is either dead or not spawned yet

		Chunk* chunk;
		entt::handle entityOwner;
		if (!m_player->GetVisibilityHandler().GetChunkByNetworkId(placeBlock.chunkId, &entityOwner, &chunk))
			return; //< ignore

		assert(chunk);
		assert(entityOwner);

		ServerEnvironment* environment = ServerEnvironment::GetEnvironment(entityOwner);

		Nz::Vector3ui voxelLoc(placeBlock.voxelLoc.x, placeBlock.voxelLoc.y, placeBlock.voxelLoc.z);
		if (!CheckCanPlaceBlock(environment, entityOwner, chunk, voxelLoc))
			return;

		ChunkWriteLock lock(chunk);

		chunk->SetFlags(ChunkFlag::PlayerModified | ChunkFlag::SaveToDatabase);
		chunk->UpdateBlock(voxelLoc, static_cast<BlockIndex>(placeBlock.newContent));
	}

	void PlayerSessionHandler::HandlePacket(Packets::C_PlaceEntity&& placeEntity)
	{
		entt::handle playerEntity = m_player->GetControlledEntityReference();
		if (!playerEntity)
			return; //< player is either dead or not spawned yet

		Chunk* chunk;
		entt::handle entityOwner;
		if (!m_player->GetVisibilityHandler().GetChunkByNetworkId(placeEntity.chunkId, &entityOwner, &chunk))
			return; //< ignore

		if (!std::isfinite(placeEntity.xPos) || !std::isfinite(placeEntity.zPos))
			return;

		float xFactor = std::round(std::clamp(placeEntity.xPos, 0.0f, 1.0f) * 2.0f) / 2.0f;
		float zFactor = std::round(std::clamp(placeEntity.zPos, 0.0f, 1.0f) * 2.0f) / 2.0f;

		const std::string& className = GetSession()->GetStringStore().GetString(placeEntity.entityClass);

		auto& serverInstance = m_player->GetServerInstance();
		std::shared_ptr<const EntityClass> entityClass = serverInstance.GetEntityRegistry().FindClass(className);
		if (!entityClass)
			return;

		ServerEnvironment* chunkEnvironment = ServerEnvironment::GetEnvironment(entityOwner);

		const Nz::ParameterList& metadata = entityClass->GetMetadata();
		auto colliderXResult = metadata.GetDoubleParameter("spawnable_collider.x");
		auto colliderYResult = metadata.GetDoubleParameter("spawnable_collider.y");
		auto colliderZResult = metadata.GetDoubleParameter("spawnable_collider.z");
		bool keepUpright = metadata.GetBooleanParameter("spawnable_keepupright").GetValueOr(false);

		Nz::Vector3f collider;
		collider.x = static_cast<float>(colliderXResult.GetValueOr(1.0));
		collider.y = static_cast<float>(colliderYResult.GetValueOr(1.0));
		collider.z = static_cast<float>(colliderZResult.GetValueOr(1.0));

		Nz::Vector3f rotationAxis;
		rotationAxis.x = static_cast<float>(metadata.GetDoubleParameter("spawnable_rotationaxis.x").GetValueOr(0.0));
		rotationAxis.y = static_cast<float>(metadata.GetDoubleParameter("spawnable_rotationaxis.y").GetValueOr(1.0));
		rotationAxis.z = static_cast<float>(metadata.GetDoubleParameter("spawnable_rotationaxis.z").GetValueOr(0.0));

		Nz::Vector3f spawnOffset;
		spawnOffset.x = static_cast<float>(metadata.GetDoubleParameter("spawnable_offset.x").GetValueOr(0.0));
		spawnOffset.y = static_cast<float>(metadata.GetDoubleParameter("spawnable_offset.y").GetValueOr(0.0));
		spawnOffset.z = static_cast<float>(metadata.GetDoubleParameter("spawnable_offset.z").GetValueOr(0.0));

		Nz::Vector3ui blockIndices(placeEntity.voxelLoc.x, placeEntity.voxelLoc.y, placeEntity.voxelLoc.z);

		auto& chunkOwnerNode = entityOwner.get<Nz::NodeComponent>();

		Nz::Vector3f chunkOffset = chunk->GetContainer().GetChunkPosition(chunk->GetIndices());

		auto cornerPos = chunk->ComputeBlockCorners(blockIndices);
		auto& corners = s_faceCorners[placeEntity.topFace];

		std::array<Nz::Vector3f, 4> cornerPositions;
		for (std::size_t i = 0; i < 4; ++i)
			cornerPositions[i] = cornerPos[corners[i]];

		Nz::Vector3f entityPos = chunkOwnerNode.ToGlobalPosition(chunkOffset + Nz::Lerp(Nz::Lerp(cornerPositions[0], cornerPositions[1], zFactor), Nz::Lerp(cornerPositions[3], cornerPositions[2], zFactor), xFactor));

		Nz::Vector3f normal = s_dirNormals[placeEntity.topFace];
		Nz::Quaternionf surfaceRotation = Nz::Quaternionf::Identity();
		if (keepUpright)
			entityPos += normal * collider * 0.5f;
		else
		{
			entityPos += normal * collider.y * 0.5f;

			Nz::Quaternionf correctionRotation = Nz::Quaternionf::RotationBetween(Nz::Vector3f::Up(), Nz::Vector3f::Forward());
			surfaceRotation = Nz::Quaternionf::CombineRotations(correctionRotation, Nz::Quaternionf::RotationBetween(Nz::Vector3f::Forward(), normal));
		}

		Nz::Quaternionf localRotation = Nz::Quaternionf(Nz::DegreeAnglef(placeEntity.entityRotation * 45.f), rotationAxis);
		Nz::Quaternionf spawnRotation = Nz::Quaternionf::CombineRotations(localRotation, surfaceRotation);

		if (!CheckCanPlaceEntity(chunkEnvironment, entityPos, spawnRotation, collider))
			return;

		Nz::Vector3f spawnPosition = entityPos - spawnRotation * spawnOffset;

		entt::handle entity = chunkEnvironment->CreateEntity();
		entity.emplace<Nz::NodeComponent>(spawnPosition, spawnRotation);
		entity.emplace<NetworkedComponent>();
		entity.emplace<ClassInstanceComponent>(entityClass);
		entity.emplace<DatabaseComponent>();

		entityClass->InitAndActivateEntity(entity);
	}

	void PlayerSessionHandler::HandlePacket(Packets::C_RemoveEntity&& removeEntity)
	{
		entt::handle playerEntity = m_player->GetControlledEntityReference();
		if (!playerEntity)
			return; //< player is either dead or not spawned yet

		entt::handle entity;
		if (!m_player->GetVisibilityHandler().GetEntityByNetworkId(removeEntity.entityId, &entity))
			return;

		if (entity)
		{
			ClassInstanceComponent::TriggerDestructionCallback(entity);
			entity.destroy();
		}
	}

	void PlayerSessionHandler::HandlePacket(Packets::C_SendChatMessage&& playerChat)
	{
		std::string_view message = static_cast<std::string_view>(playerChat.message);
		if (message == "/respawn")
		{
			const auto& spawnpoint = m_player->GetServerInstance().GetDefaultSpawnpoint();
			m_player->Respawn(spawnpoint.env, spawnpoint.position, spawnpoint.rotation);
			return;
		}
		else if (message.starts_with("/tpplanet "))
		{
			constexpr std::size_t commandLength = sizeof("/tpplanet ") - 1;

			auto& serverInstance = m_player->GetServerInstance();

			std::string_view planetIdStr = message.substr(commandLength);

			ServerEnvironment* env;

			Nz::UInt32 planetId;
			const char* last = planetIdStr.data() + planetIdStr.size();
			std::from_chars_result res = std::from_chars(planetIdStr.data(), last, planetId);
			if (res.ptr == last && res.ec == std::errc{})
			{
				// Planet id
				env = serverInstance.FindPlanetEnvironmentFromId(planetId);
				if (!env)
				{
					m_player->SendChatMessage("invalid planet id");
					return;
				}
			}
			else
			{
				// Planet name
				env = serverInstance.FindPlanetEnvironmentFromName(planetIdStr);
				if (!env)
				{
					m_player->SendChatMessage("unkown planet name");
					return;
				}
			}

			Nz::Boxf planetAABB = env->ComputeBoundingBox();

			struct IgnorePlayer : Nz::PhysObjectLayerFilter3D
			{
				bool ShouldCollide(Nz::PhysObjectLayer3D layer) const override
				{
					return layer != Constants::ObjectLayerPlayer;
				}
			};
			IgnorePlayer objectFilter;

			Nz::Physics3DSystem::RaycastHit hitInfo;

			auto& physSystem = env->GetWorld().GetSystem<Nz::Physics3DSystem>();

			Nz::Vector3f planetCenter = planetAABB.GetCenter();
			Nz::Vector3f spawnPos = planetCenter + (planetAABB.GetRadius() + Constants::PlayerColliderHeight * 2.f) * Nz::Vector3f::Up();
			if (physSystem.RaycastQueryClosest(spawnPos, planetCenter, &hitInfo, nullptr, &objectFilter))
				spawnPos = hitInfo.hitPosition + hitInfo.hitNormal * Constants::PlayerColliderHeight;

			m_player->Respawn(env, spawnPos, Nz::Quaternionf::Identity());
			return;
		}
		else if (message == "/planets")
		{
			auto& serverInstance = m_player->GetServerInstance();
			struct Entry
			{
				std::optional<Nz::UInt32> databaseId;
				std::string_view planetName;
			};

			std::vector<Entry> planetEntries;
			serverInstance.ForEachPlanetEnvironment([&](ServerPlanetEnvironment* planetEnv)
			{
				planetEntries.push_back({ planetEnv->GetDatabaseId(), planetEnv->GetName() });
			});
			std::sort(planetEntries.begin(), planetEntries.end(), [&](const auto& lhs, const auto& rhs) { return lhs.planetName < rhs.planetName; });

			std::string response = "Planet list:";
			for (const auto& planetEntry : planetEntries)
			{
				std::string_view name = !planetEntry.planetName.empty() ? planetEntry.planetName : "<unnamed planet>";
				if (planetEntry.databaseId)
					response += fmt::format("\n- {} (id: {})", name, *planetEntry.databaseId);
				else
					response += fmt::format("\n- {}", name, *planetEntry.databaseId);
			}

			m_player->SendChatMessage(std::move(response));
			return;
		}
		else if (message.starts_with("/tpplayer ") && m_player->HasPermission(PlayerPermission::Admin))
		{
			constexpr std::size_t commandLength = sizeof("/tpplayer ") - 1;

			std::string targetName(&message[commandLength], message.size() - commandLength);
			ServerPlayer* targetPlayer = m_player->GetServerInstance().FindPlayerByNickname(targetName);
			if (!targetPlayer)
			{
				m_player->SendChatMessage("player not found");
				return;
			}

			entt::handle targetEntity = targetPlayer->GetControlledEntityReference();
			if (!targetEntity)
			{
				m_player->SendChatMessage("target player has no controlled entity");
				return;
			}

			Nz::Vector3f targetPos = targetEntity.get<Nz::NodeComponent>().GetPosition();
			ServerEnvironment* targetEnvironment = ServerEnvironment::GetEnvironment(targetEntity);
			m_player->Respawn(targetEnvironment, targetPos + Nz::Vector3f::Up() * 2.f, Nz::Quaternionf::Identity());

			return;
		}
		else if (message == "/fly")
		{
			entt::handle playerEntity = m_player->GetControlledEntityReference();
			if (!playerEntity)
				return; //< player is either dead or not spawned yet

			m_player->GetCharacterController()->EnableFlying(!m_player->GetCharacterController()->IsFlying());

			Packets::S_ChatMessage chatMessage;
			chatMessage.message = (m_player->GetCharacterController()->IsFlying()) ? "fly enabled" : "fly disabled";

			GetSession()->SendPacket(std::move(chatMessage));
			return;
		}
		else if (message == "/spawnship" || message.starts_with("/spawnship "))
		{
			entt::handle playerEntity = m_player->GetControlledEntityReference();
			if (!playerEntity)
				return; //< player is either dead or not spawned yet

			constexpr std::size_t commandLength = sizeof("/spawnship ") - 1;

			int slot = 0;
			if (message.starts_with("/spawnship ") && message.size() > commandLength)
			{
				const char* last = message.data() + message.size();
				std::from_chars_result res = std::from_chars(&message[commandLength], last, slot);
				if (res.ptr != last || res.ec != std::errc{})
				{
					m_player->SendChatMessage("failed to parse ship slot");
					return;
				}

				if (slot < 0 || slot >= 3)
				{
					m_player->SendChatMessage("slot must lie in [0;3[");
					return;
				}
			}

			ServerInstance& serverInstance = m_player->GetServerInstance();

			ServerEnvironment* currentEnvironment = m_player->GetControlledEntityEnvironment();
			if (!currentEnvironment->IsRoot())
			{
				spdlog::warn("player {} tried to spawn ship but their entity is not part of their root environment", m_player->GetNickname());
				return;
			}

			Nz::NodeComponent& playerNode = playerEntity.get<Nz::NodeComponent>();
			Nz::Vector3f spawnPos = playerNode.GetPosition();
			Nz::Quaternionf spawnRot = Nz::Quaternionf::RotationBetween(Nz::Vector3f::Down(), playerNode.GetDown());

			if (!m_player->IsAuthenticated())
			{
				m_player->SendChatMessage("warning: your ship won't be saved as you're not authenticated");

				// spawn ship like before saving
				auto shipEnv = std::make_unique<ServerShipEnvironment>(serverInstance, std::nullopt, slot);
				shipEnv->GenerateShip(true);

				EnvironmentTransform planetToShip(spawnPos, spawnRot);
				shipEnv->LinkOutsideEnvironment(currentEnvironment, planetToShip);

				m_player->SetOwnedShip(std::move(shipEnv));
				return;
			}

			PlayerTokenAppComponent& playerToken = serverInstance.GetApplication().GetComponent<PlayerTokenAppComponent>();

			playerToken.QueueRequest(*m_player->GetUuid(), Nz::WebRequestMethod::Get, fmt::format("/v1/player_ship/{}", slot), {}, [&serverInstance, slot, spawnPos, spawnRot, player = m_player->CreateHandle(), playerEntity](Nz::UInt32 resultCode, const std::string& body)
			{
				if (!player || !playerEntity)
				{
					spdlog::warn("player tried to spawn ship disconnected before the database answer", player->GetNickname());
					return;
				}

				if (resultCode == 200 || resultCode == 404)
				{
					const BlockLibrary& blockLibrary = serverInstance.GetBlockLibrary();

					Nz::NodeComponent& playerNode = playerEntity.get<Nz::NodeComponent>();

					// don't allow to save ship when logged in as dev
					std::optional<Nz::Uuid> playerUuid;
					if (!player->HasPermission(PlayerPermission::Dev))
						playerUuid = player->GetUuid();
					else
						player->SendChatMessage("warning: your ship won't be saved (using dev mode)");

					auto shipEnv = std::make_unique<ServerShipEnvironment>(serverInstance, playerUuid, slot);

					if (resultCode == 200)
					{
						nlohmann::json dataDoc;
						try
						{
							dataDoc = nlohmann::json::parse(body);
							dataDoc = nlohmann::json::parse(std::string(dataDoc["ship_data"]));
						}
						catch (const std::exception& e)
						{
							spdlog::error("failed to parse ship data json: {}", e.what());
							player->SendChatMessage("failed to load ship (an internal error occurred)");
							return;
						}

						if (auto result = shipEnv->Load(dataDoc); !result)
						{
							spdlog::error("failed to parse ship data json: {}", result.GetError());
							player->SendChatMessage("failed to load ship (an internal error occurred)");
							return;
						}

						if (shipEnv->IsEmpty())
							shipEnv->GenerateShip(true);
					}
					else
						shipEnv->GenerateShip(true);

					ServerEnvironment* currentEnvironment = player->GetControlledEntityEnvironment();
					if (!currentEnvironment->IsRoot())
					{
						spdlog::error("player {} tried to spawn ship but their entity is not part of their root environment (after database request)", player->GetNickname());
						return;
					}

					EnvironmentTransform planetToShip(spawnPos, spawnRot);
					shipEnv->LinkOutsideEnvironment(currentEnvironment, planetToShip);

					player->SetOwnedShip(std::move(shipEnv));
				}
				else
				{
					spdlog::error("failed to parse ship data json: (code {}) {}", resultCode, body);
					player->SendChatMessage("failed to load ship (an internal error occurred)");
				}
			});
			return;
		}
		else if (message == "/findleak")
		{
			entt::handle playerEntity = m_player->GetControlledEntityReference();
			if (!playerEntity)
				return;

			const auto& characterController = m_player->GetCharacterController();
			Nz::Quaternionf playerRotation = characterController->GetReferenceRotation();
			Nz::Vector3f eyePos = characterController->GetEyePosition();

			ServerInstance& serverInstance = m_player->GetServerInstance();

			ServerEnvironment* currentEnvironment = ServerEnvironment::GetEnvironment(playerEntity);

			auto& physSystem = currentEnvironment->GetWorld().GetSystem<Nz::Physics3DSystem>();


			struct IgnorePlayer : Nz::PhysObjectLayerFilter3D
			{
				bool ShouldCollide(Nz::PhysObjectLayer3D layer) const override
				{
					return layer != Constants::ObjectLayerPlayer;
				}
			};
			IgnorePlayer objectFilter;

			Physics::RaycastHit hitInfo;
			if (!Physics::RaycastClosest(physSystem, eyePos, eyePos + playerRotation * Nz::Vector3f::Down() * 5.f, &hitInfo, nullptr, &objectFilter) || !hitInfo.hitEntity || !hitInfo.hitEntity.any_of<ShipExteriorComponent>())
			{
				m_player->SendChatMessage("failed to find ship (stand inside of it and try again)");
				return;
			}

			ServerShipEnvironment* shipEnv = hitInfo.hitEntity.get<ShipExteriorComponent>().ownerShip;
			Ship& ship = shipEnv->GetShip();

			DebugDrawInterface* debugDrawInterface = shipEnv->GetDebugDrawInterface();
			if (!debugDrawInterface)
			{
				m_player->SendChatMessage("debug draw is disabled on this server, path can't be shown");
				return;
			}

			Nz::Vector3f localPos = hitInfo.hitEntity.get<Nz::NodeComponent>().ToLocalPosition(eyePos);
			ChunkIndices chunkIndices = ship.GetChunkIndicesByPosition(localPos);
			Chunk* chunk = ship.GetChunk(chunkIndices);
			if (!chunk)
			{
				m_player->SendChatMessage("you're outside of the ship");
				return;
			}

			auto coordinates = chunk->ComputeCoordinates(localPos - ship.GetChunkPosition(chunk->GetIndices()));
			if (!coordinates)
			{
				m_player->SendChatMessage("you're outside of the ship");
				return;
			}

			// A* algorithm
			struct Cell
			{
				bool closed = false;
				bool open = false;
				float fScore = Nz::Infinity(); //< Cost of getting from the start cell to the goal by passing by this cell
				float gScore = Nz::Infinity(); //< Cost of getting from the start cell to this cell
				std::size_t cameFrom = Nz::MaxValue();
			};

			std::vector<Cell> cells(Ship::ChunkSize * Ship::ChunkSize * Ship::ChunkSize);

			std::size_t startId = chunk->GetBlockLocalIndex(*coordinates);

			Nz::Boxf fullBox = shipEnv->ComputeBoundingBox();

			auto Heuristic = [&](std::size_t cellId)
			{
				auto indices = chunk->GetBlockLocalIndices(cellId);
				Nz::Vector3f blockOffset = (Nz::Vector3f(indices.x, indices.z, indices.y) - Nz::Vector3f(chunk->GetSize()) * 0.5f + Nz::Vector3f(0.5f)) * chunk->GetBlockSize();

				float dist = sdRoundBox(blockOffset - fullBox.GetCenter(), fullBox.GetLengths() * 0.5f, 0.0f);
				if (dist > 0.0f)
					return -std::numeric_limits<float>::infinity(); //< Exterior = goal
				else
					return -dist;
			};

			std::vector<std::size_t> openList;
			openList.push_back(startId);

			cells[startId].open = true;
			cells[startId].fScore = 0.0f;
			cells[startId].gScore = 0.0f;

			while (!openList.empty())
			{
				auto minElementIt = std::min_element(openList.begin(), openList.end(), [&](std::size_t lhs, std::size_t rhs) { return cells[lhs].fScore < cells[rhs].fScore; });
				assert(minElementIt != openList.end());

				std::size_t current = *minElementIt;
				openList.erase(minElementIt);

				cells[current].open = false;
				cells[current].closed = true;

				auto indices = chunk->GetBlockLocalIndices(current);
				Nz::Vector3f blockOffset = (Nz::Vector3f(indices.x, indices.z, indices.y) - Nz::Vector3f(chunk->GetSize()) * 0.5f + Nz::Vector3f(0.5f)) * chunk->GetBlockSize();

				if (!fullBox.Contains(blockOffset))
				{
					// This could be optimized but it's really not a big deal for now
					std::vector<Nz::Vector3f> linePos;
					auto AddPos = [&](std::size_t cellId)
					{
						auto indices = chunk->GetBlockLocalIndices(cellId);
						spdlog::info("Cell indices: {};{};{}", indices.x, indices.y, indices.z);

						Nz::Vector3f blockOffset = (Nz::Vector3f(indices.x, indices.z, indices.y) - Nz::Vector3f(chunk->GetSize()) * 0.5f + Nz::Vector3f(0.5f)) * chunk->GetBlockSize();
						Nz::Vector3f pos = ship.GetChunkPosition(chunk->GetIndices()) + blockOffset;

						if (!linePos.empty())
							linePos.push_back(linePos.back());
						else
							linePos.push_back(pos);

						linePos.push_back(pos);
					};

					AddPos(current);

					std::size_t pathId = current;
					while (cells[pathId].cameFrom != std::numeric_limits<std::size_t>::max())
					{
						pathId = cells[pathId].cameFrom;
						AddPos(pathId);
					}

					std::size_t hash = Nz::HashCombine(shipEnv, std::string_view("Leak"));

					debugDrawInterface->DrawLines(hash, 10.0f, linePos, Nz::Color::Red());
					m_player->SendChatMessage("Found path");
					return;
				}

				Nz::FixedVector<std::size_t, 26> neightbors;
				{
					for (const auto& offset : s_neighborChunkOffset)
					{
						if (offset.x == 0 && offset.y == 0 && offset.z == 0)
							continue;

						for (std::size_t i = 0; i < 3; ++i)
						{
							if (offset[i] < 0 && indices[i] == 0)
								continue;

							if (offset[i] > 0 && indices[i] >= Ship::ChunkSize - 1)
								continue;
						}

						unsigned int blockIndex = chunk->GetBlockLocalIndex(Nz::Vector3ui(Nz::Vector3i32(indices) + offset));
						if (chunk->GetBlockContent(blockIndex) == EmptyBlockIndex)
							neightbors.push_back(blockIndex);
					}
				}

				for (std::size_t neighbor : neightbors)
				{
					if (cells[neighbor].closed)
						continue;

					if (!cells[neighbor].open)
					{
						openList.push_back(neighbor);
						cells[neighbor].open = true;
					}

					float newScore = cells[current].gScore + 1.0f;
					if (newScore >= cells[neighbor].gScore)
						continue;

					// Best path until now
					cells[neighbor].cameFrom = current;
					cells[neighbor].gScore = newScore;
					cells[neighbor].fScore = newScore + Heuristic(neighbor);
				}
			}

			m_player->SendChatMessage("No leak found");
			return;
		}
		else if (message == "/spawntree" && m_player->HasPermission(PlayerPermission::Admin))
		{
			entt::handle playerEntity = m_player->GetControlledEntityReference();
			if (!playerEntity)
				return;

			ServerInstance& serverInstance = m_player->GetServerInstance();

			ServerEnvironment* currentEnvironment = ServerEnvironment::GetEnvironment(playerEntity);

			std::shared_ptr<const EntityClass> treeClass = serverInstance.GetEntityRegistry().FindClass("tree");
			if (!treeClass)
				return;

			const auto& characterController = m_player->GetCharacterController();
			Nz::Quaternionf cameraRot = characterController->GetCameraRotation();

			struct IgnorePlayer : Nz::PhysObjectLayerFilter3D
			{
				bool ShouldCollide(Nz::PhysObjectLayer3D layer) const override
				{
					return layer != Constants::ObjectLayerPlayer;
				}
			};
			IgnorePlayer objectFilter;

			auto& playerNode = playerEntity.get<Nz::NodeComponent>();

			Nz::Vector3f cameraPos = characterController->GetEyePosition();

			Nz::Physics3DSystem::RaycastHit hitInfo;

			auto& physSystem = currentEnvironment->GetWorld().GetSystem<Nz::Physics3DSystem>();
			if (physSystem.RaycastQueryClosest(cameraPos, cameraPos + cameraRot * Nz::Vector3f::Forward() * 100.f, &hitInfo, nullptr, &objectFilter))
			{
				entt::handle entity = currentEnvironment->CreateEntity();
				entity.emplace<Nz::NodeComponent>(hitInfo.hitPosition, Nz::Quaternionf::RotationBetween(Nz::Vector3f::Forward(), hitInfo.hitNormal));
				entity.emplace<NetworkedComponent>();
				entity.emplace<DatabaseComponent>();

				auto& treeInstance = entity.emplace<ClassInstanceComponent>(treeClass);
				treeInstance.UpdateProperty<EntityPropertyType::Float>("scale", (float) std::rand() / RAND_MAX + 0.5f);

				treeClass->InitAndActivateEntity(entity);
			}

			return;
		}
		else if (message == "/removetree" && m_player->HasPermission(PlayerPermission::Admin))
		{
			entt::handle playerEntity = m_player->GetControlledEntityReference();
			if (!playerEntity)
				return;

			ServerInstance& serverInstance = m_player->GetServerInstance();

			ServerEnvironment* currentEnvironment = ServerEnvironment::GetEnvironment(playerEntity);

			std::shared_ptr<const EntityClass> treeClass = serverInstance.GetEntityRegistry().FindClass("tree");
			if (!treeClass)
				return;

			const auto& characterController = m_player->GetCharacterController();
			Nz::Quaternionf cameraRot = characterController->GetCameraRotation();

			struct IgnorePlayer : Nz::PhysObjectLayerFilter3D
			{
				bool ShouldCollide(Nz::PhysObjectLayer3D layer) const override
				{
					return layer != Constants::ObjectLayerPlayer;
				}
			};
			IgnorePlayer objectFilter;

			auto& playerNode = playerEntity.get<Nz::NodeComponent>();

			Nz::Vector3f cameraPos = characterController->GetEyePosition();

			Nz::Physics3DSystem::RaycastHit hitInfo;

			auto& physSystem = currentEnvironment->GetWorld().GetSystem<Nz::Physics3DSystem>();
			if (physSystem.RaycastQueryClosest(cameraPos, cameraPos + cameraRot * Nz::Vector3f::Forward() * 10.f, &hitInfo, nullptr, &objectFilter))
			{
				entt::registry& environmentRegistry = currentEnvironment->GetWorld().GetRegistry();
				auto classInstanceView = environmentRegistry.view<Nz::NodeComponent, ClassInstanceComponent>();
				for (auto&& [entity, entityNode, classInstance] : classInstanceView.each())
				{
					if (classInstance.GetClass() == treeClass && entityNode.GetPosition().SquaredDistance(hitInfo.hitPosition) < Nz::IntegralPow(0.5f, 2))
					{
						environmentRegistry.destroy(entity);
						m_player->SendChatMessage("Tree removed");
						return;
					}
				}
			}

			m_player->SendChatMessage("No tree found");
			return;
		}
		else if (message == "/crashserver" && m_player->HasPermission(PlayerPermission::Admin))
		{
			int* ptr = (int*) 0x01;
			*ptr = 42;
		}
		else if (message == "/crashserver 1" && m_player->HasPermission(PlayerPermission::Admin))
		{
			throw std::runtime_error("test exception");
		}
		else if (message == "/links")
		{
			m_player->SendChatMessage("--- Game ressources ---");
			m_player->SendChatMessage("Join our community on Discord: https://discord.sirlynix.be");
			m_player->SendChatMessage("Check out the wiki: https://tsom.fandom.com/fr");
			m_player->SendChatMessage("To suggest a new feature or an idea: https://tsom-idea.digitalpulse.software");
			m_player->SendChatMessage("To report an issue: https://github.com/DigitalPulseSoftware/ThisSpaceOfMine/issues");
			return;
		}
		else if (message == "/help")
		{
			m_player->SendChatMessage("--- Available commands ---");
			m_player->SendChatMessage("/help - Show this help message");
			m_player->SendChatMessage("/links - Show game resources");
			m_player->SendChatMessage("/respawn - Respawn at the default spawnpoint");
			m_player->SendChatMessage("/tpplanet <planet_id/planet_name> - Teleport to the specified planet");
			m_player->SendChatMessage("/planets - List the planets with their id/name");
			m_player->SendChatMessage("/findleak - Show a path to the outside (when inside a ship)");
			m_player->SendChatMessage("/fly - Toggle flying mode");
			m_player->SendChatMessage("/spawnship [slot] - Spawn your ship from the specified slot (default: 0). Slot must be in [0;3[");

			if (m_player->HasPermission(PlayerPermission::Admin))
			{
				m_player->SendChatMessage("/tpplayer <player_name> - Teleport to the specified player");
				m_player->SendChatMessage("/regenchunk - Regenerate the chunk you're currently in");
				m_player->SendChatMessage("/spawntree - Spawn a tree where you're looking at");
				m_player->SendChatMessage("/removetree - Remove a tree where you're looking at");
				m_player->SendChatMessage("/crashserver - Crash the server (for testing purposes)");
				m_player->SendChatMessage("/crashserver 1 - Throw an exception on the server (for testing purposes)");
			}
			return;
		}

		m_player->GetServerInstance().BroadcastChatMessage(std::move(playerChat.message), m_player->GetPlayerIndex());
	}

	void PlayerSessionHandler::HandlePacket(Packets::C_SendConsoleCommand&& consoleCommand)
	{
		if (!m_player->HasPermission(PlayerPermission::Admin))
			return;

		m_player->ExecuteConsoleCommand(consoleCommand.command);
	}

	void PlayerSessionHandler::HandlePacket(Packets::C_ToggleFlashlight&& playerInputs)
	{
		entt::handle playerEntity = m_player->GetControlledEntityReference();
		if (!playerEntity)
			return; //< player is either dead or not spawned yet

		using BoolProperty = EntityPropertyBoolValue;

		//if (std::get<BoolProperty>(entityInstance.GetProperty(flashlightProperty)).value)

		ClassInstanceComponent& playerInstance = playerEntity.get<ClassInstanceComponent>();
		Nz::UInt32 flashlightProperty = playerInstance.FindPropertyIndex("flashlight");
		NazaraAssert(flashlightProperty != playerInstance.InvalidIndex);

		bool isFlashlightEnabled = std::get<BoolProperty>(playerInstance.GetProperty(flashlightProperty)).value;
		playerInstance.UpdateProperty(flashlightProperty, BoolProperty(!isFlashlightEnabled));
	}

	void PlayerSessionHandler::HandlePacket(Packets::C_UpdatePlayerInputs&& playerInputs)
	{
		m_player->PushInputs(playerInputs.inputs);
	}

	void PlayerSessionHandler::OnDeserializationError(std::size_t packetIndex)
	{
		spdlog::warn("failed to deserialize unexpected packet {1} from peer {0}", GetSession()->GetPeerId(), PacketNames[packetIndex]);
		GetSession()->Disconnect(DisconnectionType::Kick);
	}

	void PlayerSessionHandler::OnUnexpectedPacket(std::size_t packetIndex)
	{
		spdlog::warn("received unexpected packet {1} from peer {0}", GetSession()->GetPeerId(), PacketNames[packetIndex]);
		GetSession()->Disconnect(DisconnectionType::Kick);
	}

	void PlayerSessionHandler::OnUnknownOpcode(Nz::UInt8 opcode)
	{
		spdlog::warn("received unknown packet (opcode: {1}) from peer {0}", GetSession()->GetPeerId(), +opcode);
		GetSession()->Disconnect(DisconnectionType::Kick);
	}

	bool PlayerSessionHandler::CheckCanMineBlock(const Chunk* chunk, const Nz::Vector3ui& blockIndices) const
	{
		Nz::Vector3ui chunkSize = chunk->GetSize();
		if (blockIndices.x >= chunkSize.x || blockIndices.y >= chunkSize.y || blockIndices.z >= chunkSize.z)
			return false;

		// Check that target block is not empty
		if (!chunk->HasContent() || chunk->GetBlockContent(blockIndices) == EmptyBlockIndex)
			return false;

		return true;
	}

	bool PlayerSessionHandler::CheckCanPlaceBlock(ServerEnvironment* environment, entt::handle chunkContainerEntity, const Chunk* chunk, const Nz::Vector3ui& blockIndices) const
	{
		Nz::Vector3ui chunkSize = chunk->GetSize();
		if (blockIndices.x >= chunkSize.x || blockIndices.y >= chunkSize.y || blockIndices.z >= chunkSize.z)
			return false;

		// Check that target block is empty
		if (chunk->HasContent() && chunk->GetBlockContent(blockIndices) != EmptyBlockIndex)
			return false;

		// Check that nothing blocks the way
		auto [blockCollider, colliderOffset] = chunk->BuildBlockCollider(blockIndices, 0.8f); // Test a smaller block to allow a bit of overlap

		const ChunkContainer& chunkContainer = chunk->GetContainer();

		Nz::Vector3f localOffset = chunkContainer.GetChunkPosition(chunk->GetIndices());
		localOffset += colliderOffset;

		auto& chunkContainerNode = chunkContainerEntity.get<Nz::NodeComponent>();
		Nz::Vector3f globalOffset = chunkContainerNode.ToGlobalPosition(localOffset);

		struct IgnoreTrigger : Nz::PhysObjectLayerFilter3D
		{
			bool ShouldCollide(Nz::PhysObjectLayer3D objectLayer) const override
			{
				return objectLayer != Constants::ObjectLayerStaticTrigger;
			}
		};

		IgnoreTrigger physObjectLayerFilter;

		auto& physicsSystem = environment->GetWorld().GetSystem<Nz::Physics3DSystem>();
		bool doesCollide = Physics::CollisionQuery(physicsSystem, *blockCollider, Nz::Matrix4f::Transform(globalOffset, chunkContainerNode.GetGlobalRotation()), [&](const Physics::ShapeCollisionInfo& hitInfo) -> std::optional<float>
		{
			// Ignore collisions between the chunk from the same container
			if (hitInfo.hitChunk)
			{
				if (&hitInfo.hitChunk->GetContainer() == &chunkContainer)
					return std::nullopt; //< Ignore collision
			}

			return hitInfo.penetrationDepth;
		}, nullptr, &physObjectLayerFilter);

		/*Packets::S_DebugDrawLineList debugDrawLineList;
		debugDrawLineList.uniqueHash = 42;
		debugDrawLineList.color = (doesCollide) ? Nz::Color::Red() : Nz::Color::Green();
		debugDrawLineList.duration = 5.f;
		blockCollider->BuildDebugMesh(debugDrawLineList.vertices, debugDrawLineList.indices, Nz::Matrix4f::Transform(globalOffset, chunkContainerNode.GetGlobalRotation()));

		auto& visibility = m_player->GetVisibilityHandler();

		debugDrawLineList.environmentId = visibility.GetEnvironmentId(environment);
		m_player->GetSession()->SendPacket(debugDrawLineList);*/

		if (doesCollide)
			return false;

		return true;
	}

	bool PlayerSessionHandler::CheckCanPlaceEntity(ServerEnvironment* environment, const Nz::Vector3f& position, Nz::Quaternionf& rotation, const Nz::Vector3f& collider) const
	{
		// Test with a smaller collider to avoid precision issues
		Nz::BoxCollider3D colliderBox(collider * 0.9f);

		struct IgnoreTrigger : Nz::PhysObjectLayerFilter3D
		{
			bool ShouldCollide(Nz::PhysObjectLayer3D objectLayer) const override
			{
				return objectLayer != Constants::ObjectLayerStaticTrigger;
			}
		};

		IgnoreTrigger physObjectLayerFilter;

		auto& physicsSystem = environment->GetWorld().GetSystem<Nz::Physics3DSystem>();
		bool doesCollide = Physics::CollisionQuery(physicsSystem, colliderBox, Nz::Matrix4f::Transform(position, rotation), [&](const Physics::ShapeCollisionInfo& hitInfo) -> std::optional<float>
		{
			return hitInfo.penetrationDepth;
		}, nullptr, &physObjectLayerFilter);

		/*Packets::S_DebugDrawLineList debugDrawLineList;
		debugDrawLineList.uniqueHash = 43;
		debugDrawLineList.color = (doesCollide) ? Nz::Color::Red() : Nz::Color::Green();
		debugDrawLineList.duration = 5.f;
		colliderBox.BuildDebugMesh(debugDrawLineList.vertices, debugDrawLineList.indices, Nz::Matrix4f::Transform(position, rotation));

		auto& visibility = m_player->GetVisibilityHandler();

		debugDrawLineList.environmentId = visibility.GetEnvironmentId(environment);
		m_player->GetSession()->SendPacket(debugDrawLineList);*/

		return !doesCollide;
	}
}
