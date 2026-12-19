// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#pragma once

#ifndef TSOM_COMMONLIB_SCRIPTEDCHUNKPROCESSOR_HPP
#define TSOM_COMMONLIB_SCRIPTEDCHUNKPROCESSOR_HPP

#include <CommonLib/ChunkProcessor.hpp>
#include <CommonLib/Scripting/ScriptingContext.hpp>
#include <Nazara/Core/ThreadLocalData.hpp>
#include <sol/sol.hpp>
#include <vector>

namespace tsom
{
	class BlockLibrary;

	class TSOM_COMMONLIB_API ScriptedChunkProcessor : public ChunkProcessor
	{
		public:
			ScriptedChunkProcessor(Nz::ApplicationBase& app, const BlockLibrary& blockLibrary);
			ScriptedChunkProcessor(const ScriptedChunkProcessor&) = delete;
			ScriptedChunkProcessor(ScriptedChunkProcessor&&) = delete;
			~ScriptedChunkProcessor() = default;

			Nz::Result<void, std::string> Process(Chunk& chunk, const std::unordered_map<std::string, EntityProperty>& properties) const override;

			std::span<const Property> GetProperties() const override;

			inline bool IsLoaded() const;

			Nz::Result<void, std::string> Load(std::string scriptPath);

			ScriptedChunkProcessor& operator=(const ScriptedChunkProcessor&) = delete;
			ScriptedChunkProcessor& operator=(ScriptedChunkProcessor&&) = delete;

		private:
			struct ThreadEntry;

			Nz::Result<ThreadEntry*, std::string> GetCurrentThreadEntry() const;

			struct ThreadEntry
			{
				ThreadEntry(Nz::ApplicationBase& app);

				ScriptingContext scriptingContext;
				sol::protected_function generationFunction; //< order matters
				sol::table generatorTable;
			};

			std::string m_scriptContent;
			std::string m_scriptPath;
			std::vector<Property> m_properties;
			Nz::ApplicationBase& m_app;
			mutable Nz::ThreadLocalData<ThreadEntry> m_threadEntries;
			const BlockLibrary& m_blockLibrary;
	};
}

#include <CommonLib/ScriptedChunkProcessor.inl>

#endif // TSOM_COMMONLIB_SCRIPTEDCHUNKPROCESSOR_HPP
