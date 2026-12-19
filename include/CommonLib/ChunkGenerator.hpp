// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#pragma once

#ifndef TSOM_COMMONLIB_CHUNKGENERATOR_HPP
#define TSOM_COMMONLIB_CHUNKGENERATOR_HPP

#include <CommonLib/Export.hpp>
#include <CommonLib/EntityProperties.hpp>
#include <memory>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

namespace Nz
{
	class TaskScheduler;
}

namespace tsom
{
	class Chunk;
	class ChunkContainer;
	class ChunkProcessor;

	class TSOM_COMMONLIB_API ChunkGenerator
	{
		public:
			struct ProgressMonitor;

			ChunkGenerator() = default;
			ChunkGenerator(const ChunkGenerator&) = delete;
			ChunkGenerator(ChunkGenerator&&) = delete;
			~ChunkGenerator() = default;

			void AddPass(std::shared_ptr<const ChunkProcessor> processor, std::unordered_map<std::string, EntityProperty> properties);

			void Generate(ChunkContainer& container, bool overwriteChunks) const;
			void Generate(Chunk* chunk) const;
			void Generate(std::span<Chunk*> chunks) const;

			std::shared_ptr<ProgressMonitor> GenerateAsync(Nz::TaskScheduler& taskScheduler, ChunkContainer& container, bool overwriteChunks) const;
			std::shared_ptr<ProgressMonitor> GenerateAsync(Nz::TaskScheduler& taskScheduler, Chunk* chunks) const;
			std::shared_ptr<ProgressMonitor> GenerateAsync(Nz::TaskScheduler& taskScheduler, std::span<Chunk*> chunks) const;

			ChunkGenerator& operator=(const ChunkGenerator&) = delete;
			ChunkGenerator& operator=(ChunkGenerator&&) = delete;

			struct ProgressMonitor
			{
				virtual ~ProgressMonitor() = default;

				virtual void Cancel() = 0;

				virtual float GetGlobalProgress() const = 0;
				virtual bool IsFinished() const = 0;
			};

		private:
			class PassOrchestrator;

			struct Pass
			{
				std::shared_ptr<const ChunkProcessor> processor;
				std::unordered_map<std::string, EntityProperty> properties;
			};

			std::vector<std::shared_ptr<Pass>> m_passes;
	};
}

#include <CommonLib/ChunkGenerator.inl>

#endif // TSOM_COMMONLIB_CHUNKGENERATOR_HPP
