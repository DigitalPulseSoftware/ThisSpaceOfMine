// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

namespace tsom
{
	void tsom::ChunkProcessorLibrary::Clear()
	{
		m_generators.clear();
	}

	template<typename F>
	void ChunkProcessorLibrary::ForEach(F&& callback) const
	{
		for (const auto& [key, genPtr] : m_generators)
			callback(key, *genPtr);
	}

	const ChunkProcessor* ChunkProcessorLibrary::Get(std::string_view generatorName) const
	{
		auto it = m_generators.find(generatorName);
		if (it == m_generators.end())
			return nullptr;

		return it->second.get();
	}

	void ChunkProcessorLibrary::Register(std::string generatorName, std::shared_ptr<ChunkProcessor> generator)
	{
		m_generators.insert_or_assign(std::move(generatorName), std::move(generator));
	}
}
