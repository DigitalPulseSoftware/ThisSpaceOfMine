// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#include <CommonLib/Scripting/ChunkScriptingLibrary.hpp>
#include <CommonLib/BlockLibrary.hpp>
#include <CommonLib/Chunk.hpp>
#include <CommonLib/ChunkContainer.hpp>
#include <CommonLib/ChunkLock.hpp>
#include <CommonLib/FlatChunk.hpp>
#include <CommonLib/SurfaceNetsChunk.hpp>
#include <CommonLib/Scripting/ScriptingUtils.hpp>
#include <Nazara/Physics3D/Collider3D.hpp>
#include <NazaraUtils/FunctionTraits.hpp>
#include <fmt/core.h>
#include <sol/state.hpp>
#include <spdlog/spdlog.h>
#include <numeric>

SOL_BASE_CLASSES(tsom::SurfaceNetsChunk, tsom::Chunk);
SOL_BASE_CLASSES(tsom::FlatChunk, tsom::Chunk);
SOL_DERIVED_CLASSES(tsom::Chunk, tsom::SurfaceNetsChunk, tsom::FlatChunk);

namespace tsom
{
	void ChunkScriptingLibrary::Register(sol::state& state)
	{
		RegisterBlockLibrary(state);
		RegisterChunk(state);
		RegisterChunkContainer(state);
	}

	void ChunkScriptingLibrary::RegisterBlockLibrary(sol::state& state)
	{
		state.new_usertype<BlockLibrary>("BlockLibrary",
			sol::no_constructor,
			"GetBlockIndex", LuaFunction([](sol::this_state L, const BlockLibrary& blockLibrary, std::string_view blockName) -> sol::object
			{
				BlockIndex blockIndex = blockLibrary.GetBlockIndex(blockName);
				if (blockIndex == InvalidBlockIndex)
					TriggerLuaArgError(L, 2, fmt::format("invalid block name {}", blockName));

				return sol::make_object(L, blockIndex);
			})
		);
	}

	void ChunkScriptingLibrary::RegisterChunk(sol::state& state)
	{
		struct ChunkReadLockHolder
		{
			Chunk* chunk;
		};

		state.new_usertype<ChunkReadLockHolder>("ChunkReadLock",
			sol::no_constructor,
			"GetBlockContent", sol::overload(
				LuaFunction(Nz::Overload<unsigned int>(&Chunk::GetBlockContent)),
				LuaFunction(Nz::Overload<const Nz::Vector3ui&>(&Chunk::GetBlockContent))
			),
			"GetContent", LuaFunction([](sol::this_state L, ChunkReadLockHolder& chunkReadLock)
			{
				const Chunk& chunk = *chunkReadLock.chunk;

				sol::state_view state(L);

				auto& blockLibrary = chunk.GetContainer().GetBlockLibrary();

				unsigned int blockCount = chunk.GetBlockCount();
				sol::table contentTable = state.create_table(blockCount);
				for (unsigned int i = 0; i < blockCount; ++i)
					contentTable[i + 1] = chunk.GetBlockContent(i);

				return contentTable;
			})
		);

		struct ChunkBatchUpdater
		{
			Chunk* chunk;
		};

		struct ChunkReadWriteLockHolder : ChunkReadLockHolder {};

		state.new_usertype<ChunkBatchUpdater>("ChunkBatchUpdater",
			"UpdateBlock", LuaFunction([](ChunkBatchUpdater& batchUpdater, const Nz::Vector3ui& chunkIndices, BlockIndex blockIndex)
			{
				batchUpdater.chunk->UpdateBlock(chunkIndices, blockIndex);
			})
		);

		state.new_usertype<ChunkReadWriteLockHolder>("ChunkReadWriteLock",
			sol::no_constructor,
			sol::base_classes, sol::bases<ChunkReadLockHolder>(),
			"BatchUpdate", LuaFunction([](ChunkReadWriteLockHolder& lock, sol::unsafe_function callback)
			{
				lock.chunk->BeginBatchUpdate();
				NAZARA_DEFER({ lock.chunk->EndBatchUpdate(); });

				callback(ChunkBatchUpdater{ lock.chunk });
			}),
			"Reset", LuaFunction([](sol::this_state, ChunkReadWriteLockHolder& lock, sol::stack_table contentTable)
			{
				Chunk& chunk = *lock.chunk;

				unsigned int blockCount = chunk.GetBlockCount();
				std::size_t contentSize = contentTable.size();
				if (contentSize != blockCount)
					spdlog::error("Chunk:Reset called with a table containing {} entries, {} expected", contentSize, blockCount);

				auto& blockLibrary = chunk.GetContainer().GetBlockLibrary();

				chunk.Reset([&](BlockIndex* blockIndexPtr)
				{
					std::size_t maxEntries = std::min<std::size_t>(blockCount, contentSize);
					for (std::size_t i = 0; i < maxEntries; ++i)
					{
						BlockIndex blockIndex = contentTable[i + 1].get<BlockIndex>();
						if (!blockLibrary.IsValidBlock(blockIndex))
						{
							spdlog::error("Chunk:Reset content table #{} contained invalid block index \"{}\"", i, blockIndex);
							blockIndex = EmptyBlockIndex;
						}

						*blockIndexPtr++ = blockIndex;
					}

					// If not enough blocks have been passed, fill the remaining with empty
					for (std::size_t i = maxEntries; i < blockCount; ++i)
						*blockIndexPtr++ = EmptyBlockIndex;
				});
			}),
			"UpdateBlock", LuaFunction([](ChunkReadWriteLockHolder& lock, const Nz::Vector3ui& chunkIndices, BlockIndex blockIndex)
			{
				lock.chunk->UpdateBlock(chunkIndices, blockIndex);
			})
		);

		state.new_usertype<Chunk>("Chunk",
			sol::no_constructor,
			"ComputeCoordinates", LuaFunction(&Chunk::ComputeCoordinates),
			"ComputeHitCoordinates", LuaFunction([](const Chunk& chunk, const Nz::Vector3f& hitPos, const Nz::Vector3f& hitNormal, const Nz::Collider3D& collider, std::uint32_t hitSubshapeId, sol::this_state L) -> sol::optional<sol::table>
			{
				auto hitBlock = chunk.ComputeHitCoordinates(hitPos, hitNormal, collider, hitSubshapeId);
				if (!hitBlock)
					return {};

				sol::state_view state(L);
				return state.create_table_with(
					"direction", hitBlock->direction,
					"blockIndices", hitBlock->blockIndices
				);
			}),
			"GetBlockCenterPosition", LuaFunction([](const Chunk& chunk, const Nz::Vector3ui& blockIndices)
			{
				Nz::EnumArray<Nz::BoxCorner, Nz::Vector3f> corners = chunk.ComputeBlockCorners(blockIndices);
				return std::accumulate(corners.begin(), corners.end(), Nz::Vector3f::Zero()) / corners.size();
			}),
			"GetBlockCount", sol::overload(
				LuaFunction(Nz::Overload<>(&Chunk::GetBlockCount)),
				LuaFunction(Nz::Overload<std::size_t>(&Chunk::GetBlockCount))
			),
			"GetBlockLocalIndex", LuaFunction(&Chunk::GetBlockLocalIndex),
			"GetBlockLocalIndices", LuaFunction(&Chunk::GetBlockLocalIndices),
			"GetBlockSize", LuaFunction(&Chunk::GetBlockSize),
			"GetContainer", LuaFunction([](Chunk& chunk)
			{
				return &chunk.GetContainer();
			}),
			"GetIndices", LuaFunction(&Chunk::GetIndices),
			"GetSize", LuaFunction(&Chunk::GetSize),
			"LockRead", LuaFunction([](Chunk& chunk, sol::unsafe_function callback)
			{
				ChunkReadLock readLock(&chunk);
				callback(ChunkReadLockHolder{ &chunk });
			}),
			"LockWrite", LuaFunction([](Chunk& chunk, sol::unsafe_function callback)
			{
				ChunkWriteLock writeLock(&chunk);
				callback(ChunkReadWriteLockHolder{ &chunk });
			})
		);
	}

	void ChunkScriptingLibrary::RegisterChunkContainer(sol::state& state)
	{
		state.new_usertype<ChunkContainer>("ChunkContainer",
			sol::no_constructor,
			"GetBlockIndices", LuaFunction(&ChunkContainer::GetBlockIndices),
			"GetBlockLibrary", LuaFunction([](const ChunkContainer& chunkContainer)
			{
				return &chunkContainer.GetBlockLibrary();
			}),
			"GetCenterPosition", LuaFunction(&ChunkContainer::GetCenter),
			"GetChunk", LuaFunction([](ChunkContainer& container, const ChunkIndices& chunkIndices)
			{
				return container.GetChunk(chunkIndices);
			}),
			"GetChunkCount", LuaFunction(&ChunkContainer::GetChunkCount),
			"GetChunkIndicesByBlockIndices", LuaFunction([](ChunkContainer& container, const BlockIndices& blockIndices)
			{
				Nz::Vector3ui localIndices;
				ChunkIndices chunkIndices = container.GetChunkIndicesByBlockIndices(blockIndices, &localIndices);
				return std::make_pair(chunkIndices, localIndices);
			}),
			"GetChunkIndicesByPosition", LuaFunction(&ChunkContainer::GetChunkIndicesByPosition),
			"GetChunkPosition", LuaFunction(&ChunkContainer::GetChunkPosition),
			"GetTileSize", LuaFunction(&ChunkContainer::GetTileSize)
		);
	}
}
