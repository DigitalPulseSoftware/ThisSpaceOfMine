// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#pragma once

#ifndef TSOM_SERVERLIB_DATABASE_SERVERDATABASE_HPP
#define TSOM_SERVERLIB_DATABASE_SERVERDATABASE_HPP

#include <ServerLib/Export.hpp>
#include <ServerLib/Database/Schema.hpp>
#include <NazaraUtils/FunctionRef.hpp>
#include <SQLiteCpp/Database.h>
#include <optional>
#include <string>

namespace Nz
{
	class ApplicationBase;
}

namespace tsom
{
	class TSOM_SERVERLIB_API ServerDatabase
	{
		public:
			ServerDatabase(Nz::ApplicationBase& app, const std::string& filename);
			ServerDatabase(const ServerDatabase&) = delete;
			ServerDatabase(ServerDatabase&&) noexcept = default;
			~ServerDatabase() = default;

			Nz::UInt32 CreatePlanet(const Database::Planet& planet);
			Nz::UInt32 CreatePlanetEntity(const Database::PlanetEntity& planetEntity);
			Nz::UInt32 CreatePlanetGenerator(const Database::PlanetGenerator& planetChunk);

			void DeleteAllPlanetChunks(Nz::UInt32 planetId);
			void DeleteAllPlanetGenerators(Nz::UInt32 planetId);

			void DeletePlanet(Nz::UInt32 planetId);
			void DeletePlanetChunk(Nz::UInt32 planetId, const Nz::Vector3i32& position);
			void DeletePlanetEntity(Nz::UInt32 planetEntityId);
			void DeletePlanetGenerator(Nz::UInt32 planetGeneratorId);

			void GetAllConfigs(Nz::FunctionRef<bool(Database::Config&& /*config*/)> callback) const;
			void GetAllPlanets(Nz::FunctionRef<bool(Database::Planet&& /*planet*/)> callback) const;
			void GetAllPlanetChunks(Nz::UInt32 planetId, Nz::FunctionRef<bool(Database::PlanetChunk&& /*planetChunk*/)> callback) const;
			void GetAllPlanetEntities(Nz::UInt32 planetId, Nz::FunctionRef<bool(Database::PlanetEntity&& /*planetEntities*/)> callback) const;
			void GetAllPlanetGenerators(Nz::UInt32 planetId, Nz::FunctionRef<bool(Database::PlanetGenerator&& /*planetGenerator*/)> callback) const;
			bool GetPlanetChunk(Nz::UInt32 planetId, const Nz::Vector3i32& chunkIndices, Nz::FunctionRef<void(Database::PlanetChunk&& /*planetChunk*/)> callback) const;

			void StorePlanetChunk(const Database::PlanetChunk& planetChunk);

			bool Transaction(Nz::FunctionRef<bool(ServerDatabase& database)> callback);

			void UpdatePlanet(Nz::UInt32 planetId, const Database::PlanetPartial& planet);
			void UpdatePlanetEntity(Nz::UInt32 planetEntityId, const Database::PlanetEntityPartial& planetEntity);

			ServerDatabase& operator=(const ServerDatabase&) = delete;
			ServerDatabase& operator=(ServerDatabase&&) = delete;

		private:
			void Migrate();
			void PrepareQueries();

			struct PreparedStatements
			{
				PreparedStatements(SQLite::Database& database);

				// config
				SQLite::Statement getAllConfigQuery;

				// planet
				SQLite::Statement createPlanetQuery;
				SQLite::Statement deletePlanetQuery;
				SQLite::Statement getAllPlanetQuery;
				SQLite::Statement partialUpdatePlanetQuery;

				// planet chunks
				SQLite::Statement deletePlanetChunkQuery;
				SQLite::Statement deleteAllPlanetChunksQuery;
				SQLite::Statement getAllPlanetChunksQuery;
				SQLite::Statement getPlanetChunkQuery;
				SQLite::Statement storePlanetChunkQuery;

				// planet entities
				SQLite::Statement createPlanetEntityQuery;
				SQLite::Statement deletePlanetEntityQuery;
				SQLite::Statement getAllPlanetEntitiesQuery;
				SQLite::Statement partialUpdatePlanetEntityQuery;

				// planet generators
				SQLite::Statement createPlanetGeneratorQuery;
				SQLite::Statement deleteAllPlanetGeneratorsQuery;
				SQLite::Statement deletePlanetGeneratorQuery;
				SQLite::Statement getAllPlanetGeneratorsQuery;
			};

			SQLite::Database m_database;
			mutable std::optional<PreparedStatements> m_preparedStatements;
			Nz::ApplicationBase& m_app;
	};
}


#endif // TSOM_SERVERLIB_DATABASE_SERVERDATABASE_HPP
