// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#pragma once

#ifndef TSOM_COMMONLIB_CHUNKPROCESSORLIBRARY_HPP
#define TSOM_COMMONLIB_CHUNKPROCESSORLIBRARY_HPP

#include <CommonLib/Export.hpp>
#include <CommonLib/ChunkProcessor.hpp>
#include <NazaraUtils/Assert.hpp>
#include <NazaraUtils/StringHash.hpp>
#include <memory>
#include <string>
#include <unordered_map>

namespace tsom
{
	class TSOM_COMMONLIB_API ChunkProcessorLibrary
	{
		public:
			ChunkProcessorLibrary() = default;
			ChunkProcessorLibrary(const ChunkProcessorLibrary&) = delete;
			ChunkProcessorLibrary(ChunkProcessorLibrary&&) = delete;
			~ChunkProcessorLibrary() = default;

			inline void Clear();

			template<typename F> void ForEach(F&& callback) const;

			inline const ChunkProcessor* Get(std::string_view generatorName) const;

			inline void Register(std::string generatorName, std::shared_ptr<ChunkProcessor> generator);

			ChunkProcessorLibrary& operator=(const ChunkProcessorLibrary&) = delete;
			ChunkProcessorLibrary& operator=(ChunkProcessorLibrary&&) = delete;

		private:
			std::unordered_map<std::string, std::shared_ptr<ChunkProcessor>, Nz::StringHash<>, std::equal_to<>> m_generators;
	};
}

#include <CommonLib/ChunkProcessorLibrary.inl>

#endif // TSOM_COMMONLIB_CHUNKPROCESSORLIBRARY_HPP
