// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#include <ServerLib/ChunkProcessorLibraryAppComponent.hpp>
#include <CommonLib/ScriptedChunkProcessor.hpp>
#include <Nazara/Core/ApplicationBase.hpp>
#include <Nazara/Core/FilesystemAppComponent.hpp>
#include <spdlog/spdlog.h>

namespace tsom
{
	void ChunkProcessorLibraryAppComponent::Reload()
	{
		auto& filesystem = GetApp().GetComponent<Nz::FilesystemAppComponent>();

		constexpr std::string_view scriptDirectory = "scripts/generators";

		m_chunkProcessorLibrary.Clear();
		filesystem.IterateOnDirectory(scriptDirectory, [&](std::string_view filename, const Nz::VirtualDirectory::Entry& dirEntry)
		{
			if (!std::holds_alternative<Nz::VirtualDirectory::FileEntry>(dirEntry))
				return; //< TODO: Allow recursive?

			if (!Nz::EndsWith(filename, ".lua"))
				return;

			std::shared_ptr<ScriptedChunkProcessor> chunkGenerator = std::make_shared<ScriptedChunkProcessor>(GetApp(), m_blockLibrary);
			auto result = chunkGenerator->Load(fmt::format("{}/{}", scriptDirectory, filename));
			if (!result)
			{
				spdlog::error("failed to load chunk generator {}/{}: {}", scriptDirectory, filename, result.GetError());
				return;
			}

			std::string_view baseName = filename;
			if (std::size_t offset = baseName.rfind('.'); offset != baseName.npos)
				baseName = baseName.substr(0, offset);

			m_chunkProcessorLibrary.Register(std::string(baseName), std::move(chunkGenerator));
		});
	}
}
