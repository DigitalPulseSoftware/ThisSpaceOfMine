// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

namespace tsom
{
	template<typename... Args>
	NetworkSessionManager& ServerInstance::AddSessionManager(Args&& ...args)
	{
		return *m_sessionManagers.emplace_back(std::make_unique<NetworkSessionManager>(std::forward<Args>(args)...));
	}

	inline ServerPlanetEnvironment* ServerInstance::FindPlanetEnvironmentFromId(Nz::UInt32 databaseId) const
	{
		auto it = m_planetEnvironments.find(databaseId);
		if (it == m_planetEnvironments.end())
			return nullptr;

		return it.value().get();
	}

	inline ServerPlayer* ServerInstance::FindPlayerByNickname(std::string_view nickname)
	{
		for (ServerPlayer& serverPlayer : m_players)
		{
			if (serverPlayer.GetNickname() == nickname)
				return &serverPlayer;
		}

		return nullptr;
	}

	inline const ServerPlayer* ServerInstance::FindPlayerByNickname(std::string_view nickname) const
	{
		for (const ServerPlayer& serverPlayer : m_players)
		{
			if (serverPlayer.GetNickname() == nickname)
				return &serverPlayer;
		}

		return nullptr;
	}

	inline ServerPlayer* ServerInstance::FindPlayerByUuid(const Nz::Uuid& uuid)
	{
		for (ServerPlayer& serverPlayer : m_players)
		{
			if (serverPlayer.GetUuid() == uuid)
				return &serverPlayer;
		}

		return nullptr;
	}

	inline const ServerPlayer* ServerInstance::FindPlayerByUuid(const Nz::Uuid& uuid) const
	{
		for (const ServerPlayer& serverPlayer : m_players)
		{
			if (serverPlayer.GetUuid() == uuid)
				return &serverPlayer;
		}

		return nullptr;
	}

	template<typename F>
	void ServerInstance::ForEachEnvironment(F&& functor)
	{
		for (m_currentEnvironmentIteration = 0; m_currentEnvironmentIteration < m_environments.size(); ++m_currentEnvironmentIteration)
			functor(m_environments[m_currentEnvironmentIteration]);

		m_currentEnvironmentIteration = Nz::MaxValue();
	}

	template<typename F>
	void ServerInstance::ForEachPlanetEnvironment(F&& functor)
	{
		for (const auto& [databaseId, planetEnvironment] : m_planetEnvironments)
			functor(planetEnvironment.get());
	}

	template<typename F>
	void ServerInstance::ForEachPlayer(F&& functor)
	{
		for (ServerPlayer& serverPlayer : m_players)
			functor(serverPlayer);
	}

	template<typename F>
	void ServerInstance::ForEachPlayer(F&& functor) const
	{
		for (const ServerPlayer& serverPlayer : m_players)
			functor(serverPlayer);
	}

	template<typename F>
	void ServerInstance::ForEachSpaceCell(F&& functor)
	{
		for (auto&& [indices, environmentData] : m_spaceCellEnvironments)
			functor(indices, environmentData.environment.get());
	}

	inline Nz::ApplicationBase& ServerInstance::GetApplication()
	{
		return m_application;
	}

	inline const BlockLibrary& ServerInstance::GetBlockLibrary() const
	{
		return m_blockLibrary;
	}

	inline auto ServerInstance::GetConfig() const -> const Config&
	{
		return m_config;
	}

	inline auto ServerInstance::GetDefaultSpawnpoint() const -> const Spawnpoint&
	{
		return m_defaultSpawnpoint;
	}

	inline EntityRegistry& ServerInstance::GetEntityRegistry()
	{
		return m_entityRegistry;
	}

	inline const EntityRegistry& ServerInstance::GetEntityRegistry() const
	{
		return m_entityRegistry;
	}

	inline ServerPlayer* ServerInstance::GetPlayer(PlayerIndex playerIndex)
	{
		return m_players.RetrieveFromIndex(playerIndex);
	}

	inline const ServerPlayer* ServerInstance::GetPlayer(PlayerIndex playerIndex) const
	{
		return m_players.RetrieveFromIndex(playerIndex);
	}

	inline ServerDatabase& ServerInstance::GetThreadServerDatabase()
	{
		return m_serverDatabase.GetOrCreate(m_application, m_config.databaseFile);
	}

	inline Nz::Time ServerInstance::GetTickDuration() const
	{
		return m_tickDuration;
	}

	inline Nz::TimerManager& ServerInstance::GetTickedTimerManager()
	{
		return m_tickedTimerManager;
	}

	inline void ServerInstance::ScheduleForNextTick(std::function<void()>&& callback)
	{
		m_scheduledTickFunctions.push_back(std::move(callback));
	}

	inline void ServerInstance::SetDefaultSpawnpoint(ServerEnvironment* environment, Nz::Vector3f position, Nz::Quaternionf rotation)
	{
		m_defaultSpawnpoint = Spawnpoint{ environment, rotation, position };
	}
}
