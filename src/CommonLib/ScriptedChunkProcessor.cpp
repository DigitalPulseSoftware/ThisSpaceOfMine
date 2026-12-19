// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#include <CommonLib/ScriptedChunkProcessor.hpp>
#include <CommonLib/BlockLibrary.hpp>
#include <CommonLib/Chunk.hpp>
#include <CommonLib/ChunkContainer.hpp>
#include <CommonLib/Scripting/BaseScriptingLibrary.hpp>
#include <CommonLib/Scripting/ChunkScriptingLibrary.hpp>
#include <CommonLib/Scripting/MathScriptingLibrary.hpp>
#include <CommonLib/Scripting/ScriptingProperties.hpp>
#include <CommonLib/Scripting/ScriptingUtils.hpp>
#include <Nazara/Core/ApplicationBase.hpp>
#include <Nazara/Core/FilesystemAppComponent.hpp>
#include <spdlog/spdlog.h>

namespace tsom
{
	ScriptedChunkProcessor::ScriptedChunkProcessor(Nz::ApplicationBase& app, const BlockLibrary& blockLibrary) :
	m_app(app),
	m_blockLibrary(blockLibrary)
	{
	}

	auto ScriptedChunkProcessor::GetProperties() const -> std::span<const Property>
	{
		return m_properties;
	}

	Nz::Result<void, std::string> ScriptedChunkProcessor::Process(Chunk& chunk, const std::unordered_map<std::string, EntityProperty>& properties) const
	{
		if (!IsLoaded())
			return Nz::Err("chunk generator is not loaded");

		NAZARA_TRY_VALUE(ThreadEntry* threadEntry, GetCurrentThreadEntry());

		sol::state_view state = threadEntry->scriptingContext.GetState();

		sol::table propertyTable = state.create_table(0, int(properties.size()));
		for (const auto& [propertyName, propertyValue] : properties)
			propertyTable[propertyName] = TranslatePropertyToLua(state, propertyValue);

		auto result = threadEntry->generationFunction(chunk, propertyTable);
		if (!result.valid())
		{
			sol::error err = result;
			return Nz::Err(err.what());
		}

		return Nz::Ok();
	}

	Nz::Result<void, std::string> ScriptedChunkProcessor::Load(std::string scriptPath)
	{
		auto& fs = m_app.GetComponent<Nz::FilesystemAppComponent>();

		m_scriptContent.clear();
		bool found = fs.GetFileContent(scriptPath, [&](const void* data, Nz::UInt64 size)
		{
			m_scriptContent.assign(static_cast<const char*>(data), Nz::SafeCast<std::size_t>(size));
		});

		if (!found)
			return Nz::Err(fmt::format("file {} not found", scriptPath));

		m_scriptPath = std::move(scriptPath);

		m_threadEntries.Clear();
		NAZARA_TRY_VALUE(ThreadEntry* threadEntry, GetCurrentThreadEntry());

		m_properties.clear();
		sol::optional<sol::table> propertyTable = threadEntry->generatorTable["Properties"];
		if (propertyTable)
		{
			for (auto&& [propertyNameObject, propertyDataTable] : *propertyTable)
			{
				Property property;
				property.name = propertyNameObject.as<std::string>();

				sol::table propertyData = propertyDataTable.as<sol::table>();

				std::string propertyType = propertyData["Type"];
				if (propertyType == "block")
				{
					auto& blockTypeProperty = property.propertyData.emplace<BlockTypeProperty>();
					std::string blockName = propertyData.get_or<std::string>("Default", "empty");

					BlockIndex blockIndex = m_blockLibrary.GetBlockIndex(blockName);
					if (blockIndex == InvalidBlockIndex)
					{
						spdlog::error("property {} has invalid default block type {}", property.name, blockName);
						blockTypeProperty.defaultValue = EmptyBlockIndex;
						continue;
					}

					blockTypeProperty.defaultValue = std::move(blockName);
				}
				else if (propertyType == "boolean")
				{
					auto& boolProperty = property.propertyData.emplace<BooleanProperty>();
					boolProperty.defaultValue = propertyData.get_or("Default", false);
				}
				else if (propertyType == "float")
				{
					auto& floatProperty = property.propertyData.emplace<FloatProperty>();
					floatProperty.defaultValue = propertyData.get_or("Default", 0.0f);
				}
				else if (propertyType == "float2")
				{
					auto& float2Property = property.propertyData.emplace<Float2Property>();
					float2Property.defaultValue = propertyData.get_or("Default", Nz::Vector2f::Zero());
				}
				else if (propertyType == "float3")
				{
					auto& float3Property = property.propertyData.emplace<Float3Property>();
					float3Property.defaultValue = propertyData.get_or("Default", Nz::Vector3f::Zero());
				}
				else if (propertyType == "integer")
				{
					auto& intProperty = property.propertyData.emplace<IntegerProperty>();
					intProperty.defaultValue = propertyData.get_or("Default", 0);
				}
				else
				{
					spdlog::error("property {} has unknown type {}", property.name, propertyType);
					continue;
				}

				m_properties.push_back(std::move(property));
			}
		}

		return Nz::Ok();
	}

	auto ScriptedChunkProcessor::GetCurrentThreadEntry() const -> Nz::Result<ThreadEntry*, std::string>
	{
		bool created;
		ThreadEntry& threadEntry = m_threadEntries.GetOrCreate(created, m_app);
		if (created)
		{
			NAZARA_TRY_VALUE(threadEntry.generatorTable, threadEntry.scriptingContext.Execute(m_scriptContent, m_scriptPath));
			if (!threadEntry.generatorTable.is<sol::table>())
				return Nz::Err("generator must return a table");

			sol::object generator = threadEntry.generatorTable["Generator"];
			if (!generator || !generator.is<sol::protected_function>())
				return Nz::Err("failed to get Generator function");

			threadEntry.generationFunction = generator;
		}

		return &threadEntry;
	}

	ScriptedChunkProcessor::ThreadEntry::ThreadEntry(Nz::ApplicationBase& app) :
	scriptingContext(app)
	{
		scriptingContext.RegisterLibrary<BaseScriptingLibrary>();
		scriptingContext.RegisterLibrary<MathScriptingLibrary>();
		scriptingContext.RegisterLibrary<ChunkScriptingLibrary>();

		scriptingContext.LoadDirectory("scripts/libraries");
	}
}
