// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

namespace tsom
{
	inline ChunkProcessorLibraryAppComponent::ChunkProcessorLibraryAppComponent(Nz::ApplicationBase& app, BlockLibrary& blockLibrary) :
	ApplicationComponent(app),
	m_blockLibrary(blockLibrary)
	{
		Reload();
	}

	template<typename F>
	void ChunkProcessorLibraryAppComponent::ForEach(F&& callback) const
	{
		m_chunkProcessorLibrary.ForEach(std::forward<F>(callback));
	}

	inline const ChunkProcessor* ChunkProcessorLibraryAppComponent::Get(std::string_view generatorName) const
	{
		return m_chunkProcessorLibrary.Get(generatorName);
	}
}
