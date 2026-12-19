// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#pragma once

#ifndef TSOM_SERVERLIB_CHUNKPROCESSORLIBRARYAPPCOMPONENT_HPP
#define TSOM_SERVERLIB_CHUNKPROCESSORLIBRARYAPPCOMPONENT_HPP

#include <ServerLib/Export.hpp>
#include <CommonLib/ChunkProcessorLibrary.hpp>
#include <Nazara/Core/ApplicationComponent.hpp>

namespace tsom
{
	class BlockLibrary;

	class TSOM_SERVERLIB_API ChunkProcessorLibraryAppComponent : public Nz::ApplicationComponent
	{
		public:
			inline ChunkProcessorLibraryAppComponent(Nz::ApplicationBase& app, BlockLibrary& blockLibrary);

			template<typename F> void ForEach(F&& callback) const;

			inline const ChunkProcessor* Get(std::string_view generatorName) const;

			void Reload();

		private:
			BlockLibrary& m_blockLibrary;
			ChunkProcessorLibrary m_chunkProcessorLibrary;
	};
}

#include <ServerLib/ChunkProcessorLibraryAppComponent.inl>

#endif // TSOM_SERVERLIB_CHUNKPROCESSORLIBRARYAPPCOMPONENT_HPP
