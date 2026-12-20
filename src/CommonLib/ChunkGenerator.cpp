// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#include <CommonLib/ChunkGenerator.hpp>
#include <CommonLib/Chunk.hpp>
#include <CommonLib/ChunkContainer.hpp>
#include <CommonLib/ChunkProcessor.hpp>
#include <Nazara/Core/TaskScheduler.hpp>
#include <spdlog/spdlog.h>
#include <atomic>

namespace tsom
{
	struct ChunkGenerator::PassOrchestrator : public ChunkGenerator::ProgressMonitor, public std::enable_shared_from_this<PassOrchestrator>
	{
		PassOrchestrator(Nz::TaskScheduler& taskScheduler) :
		curentPassIndex(0),
		remainingChunks(0),
		taskScheduler(taskScheduler)
		{
		}

		PassOrchestrator(Nz::TaskScheduler& taskScheduler, std::span<Chunk*> chunkList) :
		PassOrchestrator(taskScheduler)
		{
			for (Chunk* chunk : chunkList)
				chunks.push_back(chunk->shared_from_this());
		}

		PassOrchestrator(Nz::TaskScheduler& taskScheduler, ChunkContainer& container, bool overwriteChunks) :
		PassOrchestrator(taskScheduler)
		{
			if (overwriteChunks)
			{
				container.ForEachChunk([this](const ChunkIndices& /*chunkIndices*/, Chunk& chunk)
				{
					chunks.push_back(chunk.shared_from_this());
				});
			}
			else
			{
				container.ForEachChunk([this](const ChunkIndices& /*chunkIndices*/, Chunk& chunk)
				{
					if (chunk.HasFlags(ChunkFlag::Uninitialized))
						chunks.push_back(chunk.shared_from_this());
				});
			}
		}

		void Cancel() override
		{
			cancelled.test_and_set();
		}

		float GetGlobalProgress() const override
		{
			if (chunks.empty() || passes.empty()) //< avoid a division by zero
				return 1.0f;

			return float(chunks.size() * curentPassIndex.load(std::memory_order::relaxed) +
			             chunks.size() - remainingChunks.load(std::memory_order::relaxed)
			       ) / (chunks.size() * passes.size());
		}

		bool IsFinished() const override
		{
			return cancelled.test() || curentPassIndex >= passes.size();
		}

		void StartPass()
		{
			// Handle the case where no chunk has been passed and we have nothing to do
			if (chunks.empty() || passes.empty())
			{
				curentPassIndex = passes.size();
				return;
			}

			unsigned int passIndex = curentPassIndex;

			remainingChunks = chunks.size();
			for (const auto& chunkPtr : chunks)
			{
				// Avoid capturing each chunk/pass shared_ptr, capture the orchestrator instead
				taskScheduler.AddTask([passIndex, orchestrator = shared_from_this(), chunk = chunkPtr.get()]
				{
					if (orchestrator->cancelled.test())
						return;

					const auto& passPtr = orchestrator->passes[passIndex];
					auto result = passPtr->processor->Process(*chunk, passPtr->properties);
					if (!result)
					{
						ChunkIndices chunkIndices = chunk->GetIndices();
						spdlog::error("Chunk processor failed for {};{};{}: {}", chunkIndices.x, chunkIndices.y, chunkIndices.z, result.GetError());
					}

					unsigned int remainingChunkCount = --orchestrator->remainingChunks;
					if (remainingChunkCount == 0)
					{
						if (++orchestrator->curentPassIndex < orchestrator->passes.size())
							orchestrator->StartPass();
					}
				});
			}
		}

		std::atomic_flag cancelled;
		std::atomic_uint curentPassIndex;
		std::atomic_uint remainingChunks;
		std::vector<std::shared_ptr<const Pass>> passes;
		std::vector<std::shared_ptr<Chunk>> chunks;
		Nz::TaskScheduler& taskScheduler;
	};

	void ChunkGenerator::AddPass(std::shared_ptr<const ChunkProcessor> processor, std::unordered_map<std::string, EntityProperty> properties)
	{
		auto passPtr = std::make_shared<Pass>();
		passPtr->processor = std::move(processor);
		passPtr->properties = std::move(properties);

		m_passes.emplace_back(std::move(passPtr));
	}

	void ChunkGenerator::Generate(ChunkContainer& container, bool overwriteChunks) const
	{
		std::vector<Chunk*> chunks;
		if (overwriteChunks)
		{
			container.ForEachChunk([&](const ChunkIndices& /*chunkIndices*/, Chunk& chunk)
			{
				chunks.push_back(&chunk);
			});
		}
		else
		{
			container.ForEachChunk([&](const ChunkIndices& /*chunkIndices*/, Chunk& chunk)
			{
				if (chunk.HasFlags(ChunkFlag::Uninitialized))
					chunks.push_back(&chunk);
			});
		}

		return Generate(std::span(chunks));
	}

	void ChunkGenerator::Generate(Chunk* chunk) const
	{
		for (const auto& passPtr : m_passes)
		{
			auto result = passPtr->processor->Process(*chunk, passPtr->properties);
			if (!result)
			{
				ChunkIndices chunkIndices = chunk->GetIndices();
				spdlog::error("Chunk processor failed for {};{};{}: {}", chunkIndices.x, chunkIndices.y, chunkIndices.z, result.GetError());
			}
		}
	}

	void ChunkGenerator::Generate(std::span<Chunk*> chunks) const
	{
		for (Chunk* chunk : chunks)
			Generate(chunk);
	}

	auto ChunkGenerator::GenerateAsync(Nz::TaskScheduler& taskScheduler, ChunkContainer& container, bool overwriteChunks) const -> std::shared_ptr<ProgressMonitor>
	{
		auto executionOrchestrator = std::make_shared<PassOrchestrator>(taskScheduler, container, overwriteChunks);
		for (const auto& passPtr : m_passes)
			executionOrchestrator->passes.emplace_back(passPtr);

		executionOrchestrator->StartPass();

		return executionOrchestrator;
	}

	auto ChunkGenerator::GenerateAsync(Nz::TaskScheduler& taskScheduler, Chunk* chunk) const -> std::shared_ptr<ProgressMonitor>
	{
		auto executionOrchestrator = std::make_shared<PassOrchestrator>(taskScheduler, std::span(&chunk, 1));
		for (const auto& passPtr : m_passes)
			executionOrchestrator->passes.emplace_back(passPtr);

		executionOrchestrator->StartPass();

		return executionOrchestrator;
	}

	auto ChunkGenerator::GenerateAsync(Nz::TaskScheduler& taskScheduler, std::span<Chunk*> chunks) const -> std::shared_ptr<ProgressMonitor>
	{
		auto executionOrchestrator = std::make_shared<PassOrchestrator>(taskScheduler, chunks);
		for (const auto& passPtr : m_passes)
			executionOrchestrator->passes.emplace_back(passPtr);

		executionOrchestrator->StartPass();

		return executionOrchestrator;
	}
}
