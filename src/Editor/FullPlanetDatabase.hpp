// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#pragma once

#ifndef TSOM_EDITOR_FULLPLANETDATABASE_HPP
#define TSOM_EDITOR_FULLPLANETDATABASE_HPP

#include <CommonLib/Chunk.hpp>
#include <ServerLib/Database/Schema.hpp>
#include <unordered_map>
#include <vector>

namespace tsom
{
	struct FullPlanetDatabase
	{
		struct ChunkEntry
		{
			Nz::UInt32 chunkVersion;
			std::vector<Nz::UInt8> chunkData;
		};

		std::unordered_map<ChunkIndices, ChunkEntry> planetChunks;
		std::vector<Database::PlanetGenerator> planetGenerators;
		Database::PlanetPartial planetData;
	};
}

#endif // TSOM_EDITOR_FULLPLANETDATABASE_HPP
