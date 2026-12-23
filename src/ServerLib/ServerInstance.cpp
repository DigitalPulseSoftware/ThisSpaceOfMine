// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#include <ServerLib/ServerInstance.hpp>
#include <CommonLib/InternalConstants.hpp>
#include <CommonLib/Scripting/BaseScriptingLibrary.hpp>
#include <CommonLib/Scripting/ChunkScriptingLibrary.hpp>
#include <CommonLib/Scripting/MathScriptingLibrary.hpp>
#include <CommonLib/Utility/SpaceTransformations.hpp>
#include <ServerLib/ChunkProcessorLibraryAppComponent.hpp>
#include <ServerLib/ServerConfig.hpp>
#include <ServerLib/ServerPlanetEnvironment.hpp>
#include <ServerLib/ServerSpaceEnvironment.hpp>
#include <ServerLib/Components/EnvironmentEnterTriggerComponent.hpp>
#include <ServerLib/Components/EnvironmentProxyComponent.hpp>
#include <ServerLib/Components/NetworkedComponent.hpp>
#include <ServerLib/Components/ServerPlayerControlledComponent.hpp>
#include <ServerLib/Entities/ServerChunkClassLibrary.hpp>
#include <ServerLib/Entities/ServerEntityClassLibrary.hpp>
#include <ServerLib/Scripting/ServerEntityScriptingLibrary.hpp>
#include <ServerLib/Scripting/ServerScriptingLibrary.hpp>
#include <Nazara/Core/ApplicationBase.hpp>
#include <Nazara/Core/FilesystemAppComponent.hpp>
#include <Nazara/Core/StringExt.hpp>
#include <Nazara/Core/Components/NodeComponent.hpp>
#include <Nazara/Physics3D/Systems/Physics3DSystem.hpp>
#include <spdlog/spdlog.h>
#include <memory>

namespace tsom
{
	ServerInstance::ServerInstance(Nz::ApplicationBase& application, BlockLibrary& blockLibrary, Config config) :
	m_currentEnvironmentIteration(Nz::MaxValue()),
	m_players(256),
	m_tickAccumulator(Nz::Time::Zero()),
	m_tickDuration(Constants::TickDuration),
	m_tickIndex(0),
	m_application(application),
	m_blockLibrary(blockLibrary),
	m_config(std::move(config)),
	m_scriptingContext(application)
	{
		m_entityRegistry.RegisterClassLibrary<ServerChunkClassLibrary>(m_application, m_blockLibrary);
		m_entityRegistry.RegisterClassLibrary<ServerEntityClassLibrary>(m_application);

		m_scriptingContext.RegisterLibrary<BaseScriptingLibrary>();
		m_scriptingContext.RegisterLibrary<MathScriptingLibrary>();
		m_scriptingContext.RegisterLibrary<ChunkScriptingLibrary>();
		auto& entityScriptingLibrary = m_scriptingContext.RegisterLibrary<ServerEntityScriptingLibrary>(m_entityRegistry);
		m_scriptingContext.RegisterLibrary<ServerScriptingLibrary>(*this, entityScriptingLibrary);

		LoadScripts();
	}

	ServerInstance::~ServerInstance()
	{
		OnSave();

		m_sessionManagers.clear();
		m_players.Clear();
		m_planetEnvironments.clear();
		m_spaceCellEnvironments.clear();
	}

	void ServerInstance::BroadcastChatMessage(std::string message, std::optional<PlayerIndex> senderIndex)
	{
		Packets::S_ChatMessage chatMessage;
		chatMessage.message = std::move(message);
		chatMessage.playerIndex = senderIndex;

		ForEachPlayer([&](ServerPlayer& serverPlayer)
		{
			if (NetworkSession* session = serverPlayer.GetSession())
				session->SendPacket(chatMessage);
		});
	}

	ServerPlayer* ServerInstance::CreateAnonymousPlayer(NetworkSession* session, std::string nickname)
	{
		if (!m_defaultSpawnpoint.env)
		{
			spdlog::error("cannot create player: no spawnpoint set");
			return nullptr;
		}

		// Check if a player already has this nickname and rename it if it's the case
		if (FindPlayerByNickname(nickname) != nullptr)
		{
			std::string newNickname;
			unsigned int counter = 2;
			do
			{
				newNickname = fmt::format("{}_{}", nickname, counter++);
			}
			while (FindPlayerByNickname(newNickname) != nullptr);

			nickname = std::move(newNickname);
		}

		std::size_t playerIndex;

		// defer construct so player can be constructed with their index
		ServerPlayer* player = m_players.Allocate(m_players.DeferConstruct, playerIndex);
		std::construct_at(player, *this, Nz::SafeCast<PlayerIndex>(playerIndex), session, std::nullopt, std::move(nickname), 0);

		ForEachSpaceCell([&](const Nz::Vector3i32& coordinates, ServerSpaceEnvironment* spaceEnvironment)
		{
			player->AddToRootEnvironment(spaceEnvironment, coordinates);
		});

		player->Respawn(m_defaultSpawnpoint.env, m_defaultSpawnpoint.position, m_defaultSpawnpoint.rotation);

		m_newPlayers.UnboundedSet(playerIndex);

		return player;
	}

	ServerPlayer* ServerInstance::CreateAuthenticatedPlayer(NetworkSession* session, const Nz::Uuid& uuid, std::string nickname, PlayerPermissionFlags permissions)
	{
		if (!m_defaultSpawnpoint.env)
		{
			spdlog::error("cannot create player: no spawnpoint set");
			return nullptr;
		}

		// Disconnect an existing player if it exists with this uuid
		// TODO: Override the player session with this one
		if (ServerPlayer* player = FindPlayerByUuid(uuid))
			player->GetSession()->Disconnect(DisconnectionType::Kick);
		else
		{
			// Check if a player already has this nickname and rename it if it's the case
			if (ServerPlayer* player = FindPlayerByNickname(nickname))
			{
				std::string newNickname;
				unsigned int counter = 2;
				do
				{
					newNickname = fmt::format("{}_{}", nickname, counter++);
				} while (FindPlayerByNickname(newNickname) != nullptr);

				player->UpdateNickname(newNickname);
				m_pendingPlayerRename.push_back({ player->GetPlayerIndex(), std::move(newNickname) });
			}
		}

		std::size_t playerIndex;

		// defer construct so player can be constructed with their index
		ServerPlayer* player = m_players.Allocate(m_players.DeferConstruct, playerIndex);
		std::construct_at(player, *this, Nz::SafeCast<PlayerIndex>(playerIndex), session, uuid, std::move(nickname), permissions);

		ForEachSpaceCell([&](const Nz::Vector3i32& coordinates, ServerSpaceEnvironment* spaceEnvironment)
		{
			player->AddToRootEnvironment(spaceEnvironment, coordinates);
		});

		player->Respawn(m_defaultSpawnpoint.env, m_defaultSpawnpoint.position, m_defaultSpawnpoint.rotation);

		m_newPlayers.UnboundedSet(playerIndex);

		return player;
	}

	void ServerInstance::DestroyPlayer(PlayerIndex playerIndex)
	{
		ServerPlayer* player = m_players.RetrieveFromIndex(playerIndex);

		m_disconnectedPlayers.UnboundedSet(playerIndex);
		m_newPlayers.UnboundedReset(playerIndex);

		m_players.Free(playerIndex);
	}

	ServerPlanetEnvironment* ServerInstance::FindPlanetEnvironmentFromName(std::string_view planetName) const
	{
		for (const auto& [databaseId, planetEnvironment] : m_planetEnvironments)
		{
			ServerPlanetEnvironment& planetEnv = Nz::SafeCast<ServerPlanetEnvironment&>(*planetEnvironment);
			if (Nz::StringEqual(planetEnv.GetName(), planetName, Nz::CaseIndependent{}, Nz::UnicodeAware{}))
				return &planetEnv;
		}

		return nullptr;
	}

	ServerEnvironment* ServerInstance::GetOrCreateSpaceEnvironment(const Nz::Vector3i32& coordinates)
	{
		if (auto it = m_spaceCellEnvironments.find(coordinates); it != m_spaceCellEnvironments.end())
			return it->second.environment.get();

		SpaceCellEnvironmentData& environmentData = m_spaceCellEnvironments[coordinates];
		environmentData.environment = std::make_unique<ServerSpaceEnvironment>(*this, coordinates);

		ForEachPlayer([&](ServerPlayer& player)
		{
			player.AddToRootEnvironment(environmentData.environment.get(), coordinates);
		});

		return environmentData.environment.get();
	}

	const ServerEnvironment* ServerInstance::GetSpaceEnvironment(const Nz::Vector3i32& coordinates) const
	{
		auto it = m_spaceCellEnvironments.find(coordinates);
		if (it == m_spaceCellEnvironments.end())
			return nullptr;

		return it->second.environment.get();
	}

	void ServerInstance::LoadFromDatabase()
	{
		ServerDatabase& serverDatabase = GetThreadServerDatabase();
		ServerConfig databaseConfig = ServerConfig::Load(serverDatabase);

		m_planetEnvironments.clear();
		serverDatabase.GetAllPlanets([&](Database::Planet&& planetData)
		{
			LoadPlanetFromDatabase(std::move(planetData));
			return true;
		});

		if (auto it = m_planetEnvironments.find(databaseConfig.defaultSpawnpoint.planetId); it != m_planetEnvironments.end())
		{
			ServerEnvironment* planetEnv = it->second.get();
			SetDefaultSpawnpoint(planetEnv, databaseConfig.defaultSpawnpoint.position, databaseConfig.defaultSpawnpoint.rotation);
		}
	}

	void ServerInstance::LoadScripts(bool isReloading)
	{
		if (!isReloading)
		{
			m_scriptingContext.LoadDirectory("scripts/libraries");
			m_scriptingContext.LoadDirectory("scripts/entities");
			return;
		}

		std::vector<entt::registry*> registries;
		for (ServerEnvironment* environment : m_environments)
			registries.push_back(&environment->GetWorld().GetRegistry());

		m_entityRegistry.Refresh(registries, [this]
		{
			LoadScripts(false);
		});

		auto& chunkProcessorLibrary = m_application.GetComponent<ChunkProcessorLibraryAppComponent>();
		chunkProcessorLibrary.Reload();
	}

	std::unique_ptr<Nz::EnttWorld> ServerInstance::RegisterEnvironment(ServerEnvironment* environment)
	{
		NazaraAssert(std::find(m_environments.begin(), m_environments.end(), environment) == m_environments.end());
		m_environments.push_back(environment);

		if (!m_envWorldPool.empty())
		{
			std::unique_ptr<Nz::EnttWorld> world = std::move(m_envWorldPool.back());
			m_envWorldPool.pop_back();

			return world;
		}
		else
			return std::make_unique<Nz::EnttWorld>();
	}

	void ServerInstance::RegisterPlanetEnvironment(Nz::UInt32 databaseId, std::unique_ptr<ServerPlanetEnvironment>&& serverEnvironment)
	{
		NazaraAssert(!m_planetEnvironments.contains(databaseId));
		m_planetEnvironments[databaseId] = std::move(serverEnvironment);
	}

	void ServerInstance::UnregisterEnvironment(ServerEnvironment* environment, std::unique_ptr<Nz::EnttWorld>&& world)
	{
		auto it = std::find(m_environments.begin(), m_environments.end(), environment);
		assert(it != m_environments.end());

		// If we're currently iterating past the environment we're removing, we need to decrease the iteration index to avoid missing an environment
		if (m_currentEnvironmentIteration > std::distance(m_environments.begin(), it))
			m_currentEnvironmentIteration--;

		m_environments.erase(it);

		m_envWorldPool.push_back(std::move(world));
	}

	Nz::Time ServerInstance::Update(Nz::Time elapsedTime)
	{
		if (m_saveClock.RestartIfOver(m_config.saveInterval))
			OnSave();

		for (auto&& sessionManagerPtr : m_sessionManagers)
			sessionManagerPtr->Poll();

		ForEachEnvironment([](ServerEnvironment* env)
		{
			env->Update();
		});

		// Deactivate space cells
		if (m_config.inactiveSpaceCellsDisappearDelay >= Nz::Time::Zero())
		{
			if (m_inactiveSpaceCellClock.RestartIfOver(Nz::Time::Second()))
				ProcessInactiveSpaceCells(Nz::Time::Second());
		}

		// No player? Pause instance for 50ms
		if (m_config.pauseWhenEmpty && m_players.begin() == m_players.end())
			return Nz::Time::Milliseconds(50);

		constexpr std::size_t MaxDelayedTick = 20;

		m_tickAccumulator += elapsedTime;
		std::size_t tickCount = static_cast<Nz::Int64>(m_tickAccumulator / m_tickDuration);
		if (tickCount > MaxDelayedTick)
		{
			std::size_t discardedTickCount = tickCount - MaxDelayedTick;
			spdlog::warn("Update is too slow, {} ticks have been discarded to preserve realtime", discardedTickCount);
			m_tickAccumulator -= Nz::Time::Nanoseconds(Nz::Int64(discardedTickCount)) * m_tickDuration;
			tickCount = MaxDelayedTick;
		}

		for (std::size_t i = 0; i < tickCount; ++i)
		{
			OnTick(m_tickDuration);
			m_tickAccumulator -= m_tickDuration;
		}

		OnNetworkTick();

		return m_tickDuration - m_tickAccumulator;
	}

	void ServerInstance::LoadPlanetFromDatabase(Database::Planet&& planetData)
	{
		std::shared_ptr<const EntityClass> planetClass = m_entityRegistry.FindClass(planetData.type);
		if (!planetClass)
		{
			spdlog::error("Database planet {} has unknown planet type \"{}\"", planetData.id, planetData.type);
			return;
		}

		std::vector<EntityProperty> properties = planetClass->PropertiesFromJson(planetData.properties);

		auto planetEnvironment = std::make_unique<ServerPlanetEnvironment>(*this, planetData.id, planetData.name, planetData.position, planetData.chunkCount, planetData.type, std::move(properties));
		auto [cellCoordinates, localCoordinates] = SpaceTransformations::ToLocalCoordinates(planetData.position);

		ServerEnvironment* spaceEnvironment = GetOrCreateSpaceEnvironment(cellCoordinates);

		entt::handle spaceToPlanetProxy = spaceEnvironment->CreateEntity();
		spaceToPlanetProxy.emplace<Nz::NodeComponent>(localCoordinates);
		spaceToPlanetProxy.emplace<EnvironmentProxyComponent>().targetEnvironment = planetEnvironment.get();
		spaceToPlanetProxy.emplace<NetworkedComponent>();

		auto& enterTrigger = spaceToPlanetProxy.emplace<EnvironmentEnterTriggerComponent>();
		enterTrigger.aabb = planetEnvironment->ComputeBoundingBox().ScaleAroundCenter(2.f);
		enterTrigger.targetEnvironment = planetEnvironment.get();

		entt::handle planetToSpaceProxy = planetEnvironment->CreateEntity();
		planetToSpaceProxy.emplace<Nz::NodeComponent>(-localCoordinates);
		planetToSpaceProxy.emplace<EnvironmentProxyComponent>().targetEnvironment = spaceEnvironment;
		planetToSpaceProxy.emplace<NetworkedComponent>();

		RegisterPlanetEnvironment(planetData.id, std::move(planetEnvironment));
	}

	void ServerInstance::HandleNetworkEvents()
	{
		// Handle disconnected players
		for (std::size_t playerIndex : m_disconnectedPlayers.IterBits())
		{
			Packets::S_PlayerLeave playerLeave;
			playerLeave.index = Nz::SafeCast<PlayerIndex>(playerIndex);

			ForEachPlayer([&](ServerPlayer& serverPlayer)
			{
				if (NetworkSession* session = serverPlayer.GetSession())
					session->SendPacket(playerLeave);
			});

			for (auto it = m_pendingPlayerRename.begin(); it != m_pendingPlayerRename.end();)
			{
				if (it->playerIndex == playerLeave.index)
					it = m_pendingPlayerRename.erase(it);
				else
					++it;
			}
		}
		m_disconnectedPlayers.Clear();

		// Handle renaming
		for (auto&& [playerIndex, newNickname] : m_pendingPlayerRename)
		{
			Packets::S_PlayerNameUpdate playerNameUpdate;
			playerNameUpdate.index = Nz::SafeCast<PlayerIndex>(playerIndex);
			playerNameUpdate.newNickname = std::move(newNickname);

			ForEachPlayer([&](ServerPlayer& serverPlayer)
			{
				if (NetworkSession* session = serverPlayer.GetSession())
					session->SendPacket(playerNameUpdate);
			});
		}
		m_pendingPlayerRename.clear();

		// Handle newly connected players
		for (std::size_t playerIndex : m_newPlayers.IterBits())
		{
			ServerPlayer* player = m_players.RetrieveFromIndex(playerIndex);

			// Send a packet to existing players telling them someone just arrived
			Packets::S_PlayerJoin playerJoined;
			playerJoined.index = Nz::SafeCast<PlayerIndex>(playerIndex);
			playerJoined.nickname = player->GetNickname();
			playerJoined.isAuthenticated = player->IsAuthenticated();

			ForEachPlayer([&](ServerPlayer& serverPlayer)
			{
				// Don't send this to player connecting
				if (m_newPlayers.UnboundedTest(serverPlayer.GetPlayerIndex()))
					return;

				if (NetworkSession* session = serverPlayer.GetSession())
					session->SendPacket(playerJoined);
			});

			// Send a packet to the new player containing all existing players
			if (NetworkSession* session = player->GetSession())
			{
				Packets::S_GameData gameData;
				gameData.tickIndex = m_tickIndex;

				ForEachPlayer([&](ServerPlayer& serverPlayer)
				{
					auto& playerData = gameData.players.emplace_back();
					playerData.index = Nz::SafeCast<PlayerIndex>(serverPlayer.GetPlayerIndex());
					playerData.nickname = serverPlayer.GetNickname();
					playerData.isAuthenticated = serverPlayer.IsAuthenticated();
				});

				session->SendPacket(gameData);
			}
		}
		m_newPlayers.Clear();
	}

	void ServerInstance::OnNetworkTick()
	{
		ForEachPlayer([&](ServerPlayer& serverPlayer)
		{
			serverPlayer.GetVisibilityHandler().Dispatch(m_tickIndex);
		});
	}

	void ServerInstance::OnSave()
	{
		ForEachEnvironment([](ServerEnvironment* env)
		{
			env->OnSave();
		});
	}

	void ServerInstance::OnTick(Nz::Time elapsedTime)
	{
		m_tickIndex++;
		m_tickedTimerManager.Update(elapsedTime);

		// Use two lists to avoid reallocation issues if a callback were to call ScheduleForNextTick itself
		std::swap(m_scheduledTickFunctions, m_nextScheduledTickFunctions);
		for (auto& callback : m_nextScheduledTickFunctions)
			callback();
		m_nextScheduledTickFunctions.clear();

		ForEachPlayer([&](ServerPlayer& serverPlayer)
		{
			serverPlayer.Tick();
		});

		ForEachEnvironment([elapsedTime](ServerEnvironment* env)
		{
			env->OnTick(elapsedTime);
		});

		HandleNetworkEvents();
	}

	void ServerInstance::ProcessInactiveSpaceCells(Nz::Time elapsedTime)
	{
		for (auto it = m_spaceCellEnvironments.begin(); it != m_spaceCellEnvironments.end();)
		{
			Nz::Vector3i32 coordinates = it.key();
			SpaceCellEnvironmentData& spaceCellData = it.value();

			Nz::EnttWorld& environmentWorld = spaceCellData.environment->GetWorld();

			auto containedEnvironmentView = spaceCellData.environment->GetWorld().GetRegistry().view<EnvironmentProxyComponent>();
			if (!containedEnvironmentView.empty())
			{
				// Environment has planets or ships
				spaceCellData.isActive = true;
				++it;
				continue;
			}

			auto playerEnvironmentView = spaceCellData.environment->GetWorld().GetRegistry().view<ServerPlayerControlledComponent>();
			if (!playerEnvironmentView.empty())
			{
				// Environment has players
				spaceCellData.isActive = true;
				++it;
				continue;
			}

			if (spaceCellData.isActive)
			{
				spaceCellData.isActive = false;
				spaceCellData.removalTimer = m_config.inactiveSpaceCellsDisappearDelay;
				continue;
			}

			spaceCellData.removalTimer -= elapsedTime;
			if (spaceCellData.removalTimer >= Nz::Time::Zero())
			{
				++it;
				continue;
			}

			spdlog::info("removing inactive space cell {};{};{}", coordinates.x, coordinates.y, coordinates.z);
			it = m_spaceCellEnvironments.erase(it);
		}
	}
}
