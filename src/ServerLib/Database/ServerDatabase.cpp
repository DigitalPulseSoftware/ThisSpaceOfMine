// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#include <ServerLib/Database/ServerDatabase.hpp>
#include <Nazara/Core/ApplicationBase.hpp>
#include <Nazara/Core/FilesystemAppComponent.hpp>
#include <NazaraUtils/CallOnExit.hpp>
#include <sqlite3.h>
#include <SQLiteCpp/Transaction.h>
#include <spdlog/spdlog.h>
#include <tsl/hopscotch_set.h>

namespace tsom
{
	ServerDatabase::PreparedStatements::PreparedStatements(SQLite::Database& database) :
	getAllConfigQuery(database, "SELECT name, value FROM configs"),
	createPlanetQuery(database, "INSERT INTO planets(unique_id, name, chunk_count_x, chunk_count_y, chunk_count_z, type, properties, position_x, position_y, position_z) VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?) RETURNING id"),
	deletePlanetQuery(database, "DELETE FROM planets WHERE id = ?"),
	getAllPlanetQuery(database, "SELECT id, unique_id, name, chunk_count_x, chunk_count_y, chunk_count_z, type, properties, position_x, position_y, position_z FROM planets"),
	partialUpdatePlanetQuery(database, "UPDATE planets SET unique_id = ?, name = ?, chunk_count_x = ?, chunk_count_y = ?, chunk_count_z = ?, type = ?, properties = ?, position_x = ?, position_y = ?, position_z = ? WHERE id = ?"),
	deletePlanetChunkQuery(database, "DELETE FROM planet_chunks WHERE planet_id = ? AND position_x = ? AND position_y = ? AND position_z = ?"),
	deleteAllPlanetChunksQuery(database, "DELETE FROM planet_chunks WHERE planet_id = ?"),
	getAllPlanetChunksQuery(database, "SELECT position_x, position_y, position_z, version, chunk_data, cache_state FROM planet_chunks WHERE planet_id = ?"),
	getPlanetChunkQuery(database, "SELECT version, chunk_data, cache_state FROM planet_chunks WHERE planet_id = ? AND position_x = ? AND position_y = ? AND position_z = ?"),
	storePlanetChunkQuery(database, "REPLACE INTO planet_chunks(planet_id, position_x, position_y, position_z, version, chunk_data, cache_state, last_update) VALUES(?, ?, ?, ?, ?, ?, ?, datetime())"),
	createPlanetEntityQuery(database, "INSERT INTO planet_entities(unique_id, planet_id, class_name, class_version, position_x, position_y, position_z, rotation_x, rotation_y, rotation_z, rotation_w, properties, connections, last_update) VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, datetime()) RETURNING id"),
	deletePlanetEntityQuery(database, "DELETE FROM planet_entities WHERE id = ?"),
	getAllPlanetEntitiesQuery(database, "SELECT id, unique_id, class_name, class_version, position_x, position_y, position_z, rotation_x, rotation_y, rotation_z, rotation_w, properties, connections FROM planet_entities WHERE planet_id = ?"),
	partialUpdatePlanetEntityQuery(database, "UPDATE planet_entities SET class_version = ?, position_x = ?, position_y = ?, position_z = ?, rotation_x = ?, rotation_y = ?, rotation_z = ?, rotation_w = ?, properties = ?, connections = ?, last_update = datetime() WHERE id = ?"),
	createPlanetGeneratorQuery(database, "INSERT INTO planet_generators(planet_id, label, script_name, properties) VALUES (?, ?, ?, ?) RETURNING id"),
	deleteAllPlanetGeneratorsQuery(database, "DELETE FROM planet_generators WHERE planet_id = ?"),
	deletePlanetGeneratorQuery(database, "DELETE FROM planet_generators WHERE id = ?"),
	getAllPlanetGeneratorsQuery(database, "SELECT id, label, script_name, properties FROM planet_generators WHERE planet_id = ?")
	{
	}

	ServerDatabase::ServerDatabase(Nz::ApplicationBase& app, const std::string& filename) :
	m_database(filename, SQLite::OPEN_READWRITE | SQLite::OPEN_CREATE | SQLite::OPEN_NOMUTEX),
	m_app(app)
	{
		m_database.exec("PRAGMA foreign_keys = ON;");

		Migrate();
		PrepareQueries();
	}

	Nz::UInt32 ServerDatabase::CreatePlanet(const Database::Planet& planet)
	{
		NAZARA_DEFER({ m_preparedStatements->createPlanetQuery.reset(); });

		std::string propertiesStr = planet.properties.dump();
		std::string uuidStr = !planet.uniqueId.IsNull() ? planet.uniqueId.ToString() : "";

		m_preparedStatements->createPlanetQuery.bindNoCopy(1, uuidStr.data());
		m_preparedStatements->createPlanetQuery.bindNoCopy(2, planet.name.data());
		m_preparedStatements->createPlanetQuery.bind(3, planet.chunkCount.x);
		m_preparedStatements->createPlanetQuery.bind(4, planet.chunkCount.y);
		m_preparedStatements->createPlanetQuery.bind(5, planet.chunkCount.z);
		m_preparedStatements->createPlanetQuery.bindNoCopy(6, planet.type.data());
		m_preparedStatements->createPlanetQuery.bindNoCopy(7, propertiesStr.data());
		m_preparedStatements->createPlanetQuery.bind(8, planet.position.x);
		m_preparedStatements->createPlanetQuery.bind(9, planet.position.y);
		m_preparedStatements->createPlanetQuery.bind(10, planet.position.z);

		try
		{
			m_preparedStatements->createPlanetQuery.executeStep();
		}
		catch (const std::exception& e)
		{
			spdlog::error("create database query failed: {}", e.what());
		}

		return m_preparedStatements->createPlanetQuery.getColumn(0);
	}

	Nz::UInt32 ServerDatabase::CreatePlanetEntity(const Database::PlanetEntity& planetEntity)
	{
		NAZARA_DEFER({ m_preparedStatements->createPlanetEntityQuery.reset(); });

		m_preparedStatements->createPlanetEntityQuery.bind(1, planetEntity.uniqueId.ToString());
		m_preparedStatements->createPlanetEntityQuery.bind(2, planetEntity.planetId);
		m_preparedStatements->createPlanetEntityQuery.bindNoCopy(3, planetEntity.className.data());
		m_preparedStatements->createPlanetEntityQuery.bind(4, planetEntity.classVersion);
		m_preparedStatements->createPlanetEntityQuery.bind(5, planetEntity.position.x);
		m_preparedStatements->createPlanetEntityQuery.bind(6, planetEntity.position.y);
		m_preparedStatements->createPlanetEntityQuery.bind(7, planetEntity.position.z);
		m_preparedStatements->createPlanetEntityQuery.bind(8, planetEntity.rotation.x);
		m_preparedStatements->createPlanetEntityQuery.bind(9, planetEntity.rotation.y);
		m_preparedStatements->createPlanetEntityQuery.bind(10, planetEntity.rotation.z);
		m_preparedStatements->createPlanetEntityQuery.bind(11, planetEntity.rotation.w);
		m_preparedStatements->createPlanetEntityQuery.bind(12, planetEntity.properties.dump());
		m_preparedStatements->createPlanetEntityQuery.bind(13, planetEntity.connections.dump());

		m_preparedStatements->createPlanetEntityQuery.executeStep();

		return m_preparedStatements->createPlanetEntityQuery.getColumn(0);
	}

	Nz::UInt32 ServerDatabase::CreatePlanetGenerator(const Database::PlanetGenerator& planetGenerator)
	{
		NAZARA_DEFER({ m_preparedStatements->createPlanetGeneratorQuery.reset(); });

		m_preparedStatements->createPlanetGeneratorQuery.bind(1, planetGenerator.planetId);
		m_preparedStatements->createPlanetGeneratorQuery.bindNoCopy(2, planetGenerator.label.data());
		m_preparedStatements->createPlanetGeneratorQuery.bindNoCopy(3, planetGenerator.scriptName.data());
		m_preparedStatements->createPlanetGeneratorQuery.bind(4, planetGenerator.properties.dump());

		m_preparedStatements->createPlanetGeneratorQuery.executeStep();

		return m_preparedStatements->createPlanetGeneratorQuery.getColumn(0);
	}

	void ServerDatabase::DeleteAllPlanetChunks(Nz::UInt32 planetId)
	{
		NAZARA_DEFER({ m_preparedStatements->deleteAllPlanetChunksQuery.reset(); });

		m_preparedStatements->deleteAllPlanetChunksQuery.bind(1, planetId);

		m_preparedStatements->deleteAllPlanetChunksQuery.exec();
	}

	void ServerDatabase::DeleteAllPlanetGenerators(Nz::UInt32 planetId)
	{
		NAZARA_DEFER({ m_preparedStatements->deleteAllPlanetGeneratorsQuery.reset(); });

		m_preparedStatements->deleteAllPlanetGeneratorsQuery.bind(1, planetId);

		m_preparedStatements->deleteAllPlanetGeneratorsQuery.exec();
	}

	void ServerDatabase::DeletePlanet(Nz::UInt32 planetId)
	{
		NAZARA_DEFER({ m_preparedStatements->deletePlanetQuery.reset(); });

		m_preparedStatements->deletePlanetQuery.bind(1, planetId);

		m_preparedStatements->deletePlanetQuery.exec();
	}

	void ServerDatabase::DeletePlanetChunk(Nz::UInt32 planetId, const Nz::Vector3i32& position)
	{
		NAZARA_DEFER({ m_preparedStatements->deletePlanetChunkQuery.reset(); });

		m_preparedStatements->deletePlanetChunkQuery.bind(1, planetId);
		m_preparedStatements->deletePlanetChunkQuery.bind(2, position.x);
		m_preparedStatements->deletePlanetChunkQuery.bind(3, position.y);
		m_preparedStatements->deletePlanetChunkQuery.bind(4, position.z);

		m_preparedStatements->deletePlanetChunkQuery.exec();
	}

	void ServerDatabase::DeletePlanetEntity(Nz::UInt32 planetEntityId)
	{
		NAZARA_DEFER({ m_preparedStatements->deletePlanetEntityQuery.reset(); });

		m_preparedStatements->deletePlanetEntityQuery.bind(1, planetEntityId);

		m_preparedStatements->deletePlanetEntityQuery.exec();
	}

	void ServerDatabase::DeletePlanetGenerator(Nz::UInt32 planetGeneratorId)
	{
		NAZARA_DEFER({ m_preparedStatements->deletePlanetGeneratorQuery.reset(); });

		m_preparedStatements->deletePlanetGeneratorQuery.bind(1, planetGeneratorId);

		m_preparedStatements->deletePlanetGeneratorQuery.exec();
	}

	void ServerDatabase::GetAllConfigs(Nz::FunctionRef<bool(Database::Config&& /*config*/)> callback) const
	{
		NAZARA_DEFER({ m_preparedStatements->getAllConfigQuery.reset(); });
		while (m_preparedStatements->getAllConfigQuery.executeStep())
		{
			Database::Config config;
			config.name = m_preparedStatements->getAllConfigQuery.getColumn(0).getText();
			config.value = nlohmann::json::parse(m_preparedStatements->getAllConfigQuery.getColumn(1).getText());

			if (!callback(std::move(config)))
				break;
		}
	}

	void ServerDatabase::GetAllPlanets(Nz::FunctionRef<bool(Database::Planet&& /*planet*/)> callback) const
	{
		NAZARA_DEFER({ m_preparedStatements->getAllPlanetQuery.reset(); });
		while (m_preparedStatements->getAllPlanetQuery.executeStep())
		{
			Database::Planet planet;
			planet.id = m_preparedStatements->getAllPlanetQuery.getColumn(0);
			std::string uuidStr = m_preparedStatements->getAllPlanetQuery.getColumn(1);
			planet.uniqueId = !uuidStr.empty() ? Nz::Uuid::FromString(uuidStr) : Nz::Uuid();
			planet.name = m_preparedStatements->getAllPlanetQuery.getColumn(2).getText();
			planet.chunkCount.x = m_preparedStatements->getAllPlanetQuery.getColumn(3);
			planet.chunkCount.y = m_preparedStatements->getAllPlanetQuery.getColumn(4);
			planet.chunkCount.z = m_preparedStatements->getAllPlanetQuery.getColumn(5);
			planet.type = m_preparedStatements->getAllPlanetQuery.getColumn(6).getText();
			planet.properties = nlohmann::json::parse(m_preparedStatements->getAllPlanetQuery.getColumn(7).getText());
			planet.position.x = m_preparedStatements->getAllPlanetQuery.getColumn(8);
			planet.position.y = m_preparedStatements->getAllPlanetQuery.getColumn(9);
			planet.position.z = m_preparedStatements->getAllPlanetQuery.getColumn(10);

			if (!callback(std::move(planet)))
				break;
		}
	}

	void ServerDatabase::GetAllPlanetEntities(Nz::UInt32 planetId, Nz::FunctionRef<bool(Database::PlanetEntity&& /*planetEntities*/)> callback) const
	{
		NAZARA_DEFER({ m_preparedStatements->getAllPlanetEntitiesQuery.reset(); });

		m_preparedStatements->getAllPlanetEntitiesQuery.bind(1, planetId);

		while (m_preparedStatements->getAllPlanetEntitiesQuery.executeStep())
		{
			Database::PlanetEntity planetEntity;
			planetEntity.planetId = planetId;

			planetEntity.id = m_preparedStatements->getAllPlanetEntitiesQuery.getColumn(0);
			planetEntity.uniqueId = Nz::Uuid::FromString(m_preparedStatements->getAllPlanetEntitiesQuery.getColumn(1).getText());
			planetEntity.className = m_preparedStatements->getAllPlanetEntitiesQuery.getColumn(2).getText();
			planetEntity.classVersion = m_preparedStatements->getAllPlanetEntitiesQuery.getColumn(3);
			planetEntity.position.x = Nz::SafeCaster(m_preparedStatements->getAllPlanetEntitiesQuery.getColumn(4).getDouble());
			planetEntity.position.y = Nz::SafeCaster(m_preparedStatements->getAllPlanetEntitiesQuery.getColumn(5).getDouble());
			planetEntity.position.z = Nz::SafeCaster(m_preparedStatements->getAllPlanetEntitiesQuery.getColumn(6).getDouble());
			planetEntity.rotation.x = Nz::SafeCaster(m_preparedStatements->getAllPlanetEntitiesQuery.getColumn(7).getDouble());
			planetEntity.rotation.y = Nz::SafeCaster(m_preparedStatements->getAllPlanetEntitiesQuery.getColumn(8).getDouble());
			planetEntity.rotation.z = Nz::SafeCaster(m_preparedStatements->getAllPlanetEntitiesQuery.getColumn(9).getDouble());
			planetEntity.rotation.w = Nz::SafeCaster(m_preparedStatements->getAllPlanetEntitiesQuery.getColumn(10).getDouble());
			planetEntity.properties = nlohmann::json::parse(m_preparedStatements->getAllPlanetEntitiesQuery.getColumn(11).getText());
			planetEntity.connections = nlohmann::json::parse(m_preparedStatements->getAllPlanetEntitiesQuery.getColumn(12).getText());

			if (!callback(std::move(planetEntity)))
				break;
		}
	}

	void ServerDatabase::GetAllPlanetGenerators(Nz::UInt32 planetId, Nz::FunctionRef<bool(Database::PlanetGenerator&& /*planetGenerator*/)> callback) const
	{
		NAZARA_DEFER({ m_preparedStatements->getAllPlanetGeneratorsQuery.reset(); });
		m_preparedStatements->getAllPlanetGeneratorsQuery.bind(1, planetId);

		while (m_preparedStatements->getAllPlanetGeneratorsQuery.executeStep())
		{
			Database::PlanetGenerator planetGenerator;
			planetGenerator.id = m_preparedStatements->getAllPlanetGeneratorsQuery.getColumn(0);
			planetGenerator.planetId = planetId;
			planetGenerator.label = m_preparedStatements->getAllPlanetGeneratorsQuery.getColumn(1).getText();
			planetGenerator.scriptName = m_preparedStatements->getAllPlanetGeneratorsQuery.getColumn(2).getText();
			planetGenerator.properties = nlohmann::json::parse(m_preparedStatements->getAllPlanetGeneratorsQuery.getColumn(3).getText());

			if (!callback(std::move(planetGenerator)))
				break;
		}
	}

	void ServerDatabase::GetAllPlanetChunks(Nz::UInt32 planetId, Nz::FunctionRef<bool(Database::PlanetChunk&& /*planetChunk*/)> callback) const
	{
		NAZARA_DEFER({ m_preparedStatements->getAllPlanetChunksQuery.reset(); });
		m_preparedStatements->getAllPlanetChunksQuery.bind(1, planetId);

		while (m_preparedStatements->getAllPlanetChunksQuery.executeStep())
		{
			Database::PlanetChunk planetChunk;
			planetChunk.planetId = planetId;
			planetChunk.position.x = Nz::SafeCaster(m_preparedStatements->getAllPlanetChunksQuery.getColumn(0).getDouble());
			planetChunk.position.y = Nz::SafeCaster(m_preparedStatements->getAllPlanetChunksQuery.getColumn(1).getDouble());
			planetChunk.position.z = Nz::SafeCaster(m_preparedStatements->getAllPlanetChunksQuery.getColumn(2).getDouble());
			planetChunk.version = m_preparedStatements->getAllPlanetChunksQuery.getColumn(3);

			SQLite::Column column = m_preparedStatements->getAllPlanetChunksQuery.getColumn(4);
			const Nz::UInt8* chunkData = static_cast<const Nz::UInt8*>(column.getBlob());
			planetChunk.chunkData = std::span(chunkData, chunkData + column.getBytes());

			planetChunk.cacheState = m_preparedStatements->getAllPlanetChunksQuery.getColumn(5).getInt() != 0;

			if (!callback(std::move(planetChunk)))
				break;
		}
	}

	bool ServerDatabase::GetPlanetChunk(Nz::UInt32 planetId, const Nz::Vector3i32& chunkIndices, Nz::FunctionRef<void(Database::PlanetChunk&& /*PlanetChunk*/)> callback) const
	{
		NAZARA_DEFER({ m_preparedStatements->getPlanetChunkQuery.reset(); });
		m_preparedStatements->getPlanetChunkQuery.bind(1, planetId);
		m_preparedStatements->getPlanetChunkQuery.bind(2, chunkIndices.x);
		m_preparedStatements->getPlanetChunkQuery.bind(3, chunkIndices.y);
		m_preparedStatements->getPlanetChunkQuery.bind(4, chunkIndices.z);

		int resultCode;
		for (;;)
		{
			resultCode = m_preparedStatements->getPlanetChunkQuery.tryExecuteStep();
			if (resultCode != SQLITE_BUSY)
				break;

			std::this_thread::yield();
		}

		if (resultCode == SQLITE_DONE)
			return false; //< row doesn't exist

		if (resultCode != SQLITE_ROW)
		{
			spdlog::error("getPlanetChunkQuery query failed: {} (error code: {})", m_database.getErrorMsg(), resultCode);
			return false;
		}

		Database::PlanetChunk planetChunk;
		planetChunk.planetId = planetId;
		planetChunk.position.x = chunkIndices.x;
		planetChunk.position.y = chunkIndices.y;
		planetChunk.position.z = chunkIndices.z;
		planetChunk.version = m_preparedStatements->getPlanetChunkQuery.getColumn(0);

		SQLite::Column column = m_preparedStatements->getPlanetChunkQuery.getColumn(1);
		const Nz::UInt8* chunkData = static_cast<const Nz::UInt8*>(column.getBlob());
		planetChunk.chunkData = std::span(chunkData, chunkData + column.getBytes());

		planetChunk.cacheState = m_preparedStatements->getPlanetChunkQuery.getColumn(2).getInt() != 0;

		callback(std::move(planetChunk));
		return true;
	}

	void ServerDatabase::Migrate()
	{
		tsl::hopscotch_set<std::string, std::hash<std::string_view>, std::equal_to<>> migrated;
		if (m_database.tableExists("migration"))
		{
			SQLite::Statement query(m_database, "SELECT name FROM migration");
			while (query.executeStep())
				migrated.insert(query.getColumn(0).getText());
		}

		std::vector<std::string> remainingMigrationScripts;

		auto& fs = m_app.GetComponent<Nz::FilesystemAppComponent>();
		fs.IterateOnDirectory("database/server", [&](std::string_view entryName, Nz::VirtualDirectory::Entry entry)
		{
			if (!std::holds_alternative<Nz::VirtualDirectory::FileEntry>(entry))
				return; //< not a file

			if (!Nz::EndsWith(entryName, ".sql"))
				return; //< not a migration script

			if (!migrated.contains(entryName))
				remainingMigrationScripts.emplace_back(entryName);
		});

		if (remainingMigrationScripts.empty())
			return;

		std::sort(remainingMigrationScripts.begin(), remainingMigrationScripts.end());

		SQLite::Transaction transaction(m_database);

		for (const std::string& migrationScript : remainingMigrationScripts)
		{
			try
			{
				bool success = fs.GetFileContent(fmt::format("database/server/{0}", migrationScript), [&](const void* data, Nz::UInt64 size)
				{
					std::string scriptContent(static_cast<const char*>(data), Nz::SafeCast<std::size_t>(size));
					m_database.exec(scriptContent);
				});

				// We have to create the statement after the first migration script has been executed
				SQLite::Statement insertTransaction(m_database, "INSERT INTO migration(name) VALUES(?)");
				insertTransaction.bindNoCopy(1, migrationScript.c_str());
				insertTransaction.exec();

				if (!success)
					throw std::runtime_error("failed to read");
			}
			catch (const std::exception& e)
			{
				spdlog::error("[Database Migration] failed to execute migration script {0}: {1}", migrationScript, e.what());
				transaction.rollback();

				throw std::runtime_error("failed to migrate database");
			}
		}

		try
		{
			transaction.commit();
		}
		catch (const std::exception& e)
		{
			spdlog::error("[Database Migration] failed to commit migration: {0}", e.what());
			throw std::runtime_error("failed to migrate database");
		}
	}

	void ServerDatabase::PrepareQueries()
	{
		m_preparedStatements.emplace(m_database);
	}

	void ServerDatabase::StorePlanetChunk(const Database::PlanetChunk& planetChunk)
	{
		NAZARA_DEFER({
			try
			{
				m_preparedStatements->storePlanetChunkQuery.reset();
			}
			catch (const SQLite::Exception& e)
			{
				spdlog::error("store planet chunk query failed: {} (error code: {})", e.getErrorStr(), e.getErrorCode());
			}
		});

		m_preparedStatements->storePlanetChunkQuery.bind(1, planetChunk.planetId);
		m_preparedStatements->storePlanetChunkQuery.bind(2, planetChunk.position.x);
		m_preparedStatements->storePlanetChunkQuery.bind(3, planetChunk.position.y);
		m_preparedStatements->storePlanetChunkQuery.bind(4, planetChunk.position.z);
		m_preparedStatements->storePlanetChunkQuery.bind(5, planetChunk.version);
		m_preparedStatements->storePlanetChunkQuery.bindNoCopy(6, planetChunk.chunkData.data(), Nz::SafeCaster(planetChunk.chunkData.size()));
		m_preparedStatements->storePlanetChunkQuery.bind(7, planetChunk.cacheState ? 1 : 0);

		int resultCode;
		for (;;)
		{
			resultCode = m_preparedStatements->storePlanetChunkQuery.tryExecuteStep();
			if (resultCode != SQLITE_BUSY)
				break;

			std::this_thread::yield();
		}

		if (resultCode != SQLITE_DONE)
			spdlog::error("storePlanetChunkQuery query failed: {} (error code: {})", m_database.getErrorMsg(), resultCode);
	}

	bool ServerDatabase::Transaction(Nz::FunctionRef<bool(ServerDatabase& database)> callback)
	{
		m_database.exec("BEGIN TRANSACTION");

		if (callback(*this))
		{
			int resultCode;
			for (;;)
			{
				resultCode = m_database.tryExec("COMMIT TRANSACTION");
				if (resultCode != SQLITE_BUSY)
					break;

				std::this_thread::yield();
			}

			if (resultCode != SQLITE_OK)
			{
				spdlog::error("failed to commit transaction: {} (error code: {})", m_database.getErrorMsg(), resultCode);
				m_database.exec("ROLLBACK TRANSACTION");
				return false;
			}

			return true;
		}
		else
		{
			m_database.exec("ROLLBACK TRANSACTION");
			return false;
		}
	}

	void ServerDatabase::UpdatePlanet(Nz::UInt32 planetId, const Database::PlanetPartial& planet)
	{
		NAZARA_DEFER({ m_preparedStatements->partialUpdatePlanetQuery.reset(); });

		std::string propertiesStr = planet.properties.dump();
		std::string uuidStr = !planet.uniqueId.IsNull() ? planet.uniqueId.ToString() : "";

		m_preparedStatements->partialUpdatePlanetQuery.bindNoCopy(1, uuidStr.data());
		m_preparedStatements->partialUpdatePlanetQuery.bindNoCopy(2, planet.name.data());
		m_preparedStatements->partialUpdatePlanetQuery.bind(3, planet.chunkCount.x);
		m_preparedStatements->partialUpdatePlanetQuery.bind(4, planet.chunkCount.y);
		m_preparedStatements->partialUpdatePlanetQuery.bind(5, planet.chunkCount.z);
		m_preparedStatements->partialUpdatePlanetQuery.bindNoCopy(6, planet.type.data());
		m_preparedStatements->partialUpdatePlanetQuery.bindNoCopy(7, propertiesStr.data());
		m_preparedStatements->partialUpdatePlanetQuery.bind(8, planet.position.x);
		m_preparedStatements->partialUpdatePlanetQuery.bind(9, planet.position.y);
		m_preparedStatements->partialUpdatePlanetQuery.bind(10, planet.position.z);
		m_preparedStatements->partialUpdatePlanetQuery.bind(11, planetId);

		try
		{
			m_preparedStatements->partialUpdatePlanetQuery.exec();
		}
		catch (const std::exception& e)
		{
			spdlog::error("update planet query failed: {}", e.what());
		}
	}

	void ServerDatabase::UpdatePlanetEntity(Nz::UInt32 planetEntityId, const Database::PlanetEntityPartial& planetEntity)
	{
		NAZARA_DEFER({ m_preparedStatements->partialUpdatePlanetEntityQuery.reset(); });

		m_preparedStatements->partialUpdatePlanetEntityQuery.bind(1, planetEntity.classVersion);
		m_preparedStatements->partialUpdatePlanetEntityQuery.bind(2, planetEntity.position.x);
		m_preparedStatements->partialUpdatePlanetEntityQuery.bind(3, planetEntity.position.y);
		m_preparedStatements->partialUpdatePlanetEntityQuery.bind(4, planetEntity.position.z);
		m_preparedStatements->partialUpdatePlanetEntityQuery.bind(5, planetEntity.rotation.x);
		m_preparedStatements->partialUpdatePlanetEntityQuery.bind(6, planetEntity.rotation.y);
		m_preparedStatements->partialUpdatePlanetEntityQuery.bind(7, planetEntity.rotation.z);
		m_preparedStatements->partialUpdatePlanetEntityQuery.bind(8, planetEntity.rotation.w);
		m_preparedStatements->partialUpdatePlanetEntityQuery.bind(9, planetEntity.properties.dump());
		m_preparedStatements->partialUpdatePlanetEntityQuery.bind(10, planetEntity.connections.dump());
		m_preparedStatements->partialUpdatePlanetEntityQuery.bind(11, planetEntityId);

		m_preparedStatements->partialUpdatePlanetEntityQuery.exec();
	}
}
