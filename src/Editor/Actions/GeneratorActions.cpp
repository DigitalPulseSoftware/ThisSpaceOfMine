// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#include <Editor/Actions/GeneratorActions.hpp>
#include <Editor/SystemEditionState.hpp>

namespace tsom
{
	AddGeneratorAction::AddGeneratorAction(Nz::UInt32 actionIndex, Nz::Uuid planetUuid) :
	EditorActionBase("add_generator", actionIndex, "Add generator"),
	m_planetUuid(planetUuid)
	{
	}

	void AddGeneratorAction::Apply(SystemEditionState& systemEdition)
	{
		m_createdGeneratorIndex = systemEdition.AddPlanetGenerator(m_planetUuid);
	}

	void AddGeneratorAction::Revert(SystemEditionState& systemEdition)
	{
		systemEdition.RemovePlanetGenerator(m_planetUuid, m_createdGeneratorIndex);
	}


	RemoveGeneratorAction::RemoveGeneratorAction(Nz::UInt32 actionIndex, Nz::Uuid planetUuid, std::size_t generatorIndex) :
	EditorActionBase("remove_generator", actionIndex, "Remove generator"),
	m_generatorIndex(generatorIndex),
	m_planetUuid(planetUuid)
	{
	}

	void RemoveGeneratorAction::Apply(SystemEditionState& systemEdition)
	{
		systemEdition.RemovePlanetGenerator(m_planetUuid, m_generatorIndex, [&](Database::PlanetGenerator&& generator)
		{
			m_removedGenerator = std::move(generator);
		});
	}

	void RemoveGeneratorAction::Revert(SystemEditionState& systemEdition)
	{
		systemEdition.AddPlanetGenerator(m_planetUuid, m_generatorIndex, std::move(m_removedGenerator));
	}


	SwapGeneratorAction::SwapGeneratorAction(Nz::UInt32 actionIndex, Nz::Uuid planetUuid, std::size_t generatorIndex1, std::size_t generatorIndex2) :
	EditorActionBase("swap_generators", actionIndex, "Move generator"),
	m_generatorIndex1(generatorIndex1),
	m_generatorIndex2(generatorIndex2),
	m_planetUuid(planetUuid)
	{
	}

	void SwapGeneratorAction::Apply(SystemEditionState& systemEdition)
	{
		systemEdition.SwapPlanetGenerators(m_planetUuid, m_generatorIndex1, m_generatorIndex2);
	}

	void SwapGeneratorAction::Revert(SystemEditionState& systemEdition)
	{
		systemEdition.SwapPlanetGenerators(m_planetUuid, m_generatorIndex1, m_generatorIndex2);
	}


	UpdateGeneratorAction::UpdateGeneratorAction(std::string_view id, Nz::UInt32 actionIndex, std::string_view name, Nz::Uuid planetUuid, std::size_t generatorIndex) :
	EditorActionBase(id, actionIndex, name),
	m_generatorIndex(generatorIndex),
	m_planetUuid(planetUuid)
	{
	}

	bool UpdateGeneratorAction::MergeImpl(const EditorActionBase& other)
	{
		const UpdateGeneratorAction& updateGeneratorAction = Nz::SafeCast<const UpdateGeneratorAction&>(other);
		if (m_planetUuid != updateGeneratorAction.m_planetUuid)
			return false;

		if (m_generatorIndex != updateGeneratorAction.m_generatorIndex)
			return false;

		return true;
	}


	UpdateGeneratorLabelAction::UpdateGeneratorLabelAction(Nz::UInt32 actionIndex, Nz::Uuid planetUuid, std::size_t generatorIndex, std::string label) :
	UpdateGeneratorAction("update_generator_label", actionIndex, "Update generator label", planetUuid, generatorIndex),
	m_label(std::move(label))
	{
	}

	void UpdateGeneratorLabelAction::Apply(SystemEditionState& systemEdition)
	{
		systemEdition.UpdatePlanetGenerator(m_planetUuid, m_generatorIndex, [this](Database::PlanetGenerator& generatorData)
		{
			m_previousLabel = std::move(generatorData.label);
			generatorData.label = m_label;
			return SystemEditionState::PlanetGeneratorInvalidation::Label;
		});
	}

	void UpdateGeneratorLabelAction::Revert(SystemEditionState& systemEdition)
	{
		systemEdition.UpdatePlanetGenerator(m_planetUuid, m_generatorIndex, [this](Database::PlanetGenerator& generatorData)
		{
			generatorData.label = std::move(m_previousLabel);
			return SystemEditionState::PlanetGeneratorInvalidation::Label;
		});
	}

	bool UpdateGeneratorLabelAction::MergeImpl(const EditorActionBase& other)
	{
		if (!UpdateGeneratorAction::MergeImpl(other))
			return false;

		const UpdateGeneratorLabelAction& updateGeneratorAction = Nz::SafeCast<const UpdateGeneratorLabelAction&>(other);
		m_label = updateGeneratorAction.m_label;

		return true;
	}


	UpdateGeneratorPropertyAction::UpdateGeneratorPropertyAction(Nz::UInt32 actionIndex, Nz::Uuid planetUuid, std::size_t generatorIndex, std::string propertyName, EntityProperty propertyValue) :
	UpdateGeneratorAction("update_generator_property", actionIndex, "Update generator property " + propertyName, planetUuid, generatorIndex),
	m_propertyName(std::move(propertyName)),
	m_newValue(std::move(propertyValue))
	{
	}

	void UpdateGeneratorPropertyAction::Apply(SystemEditionState& systemEdition)
	{
		systemEdition.UpdatePlanetGenerator(m_planetUuid, m_generatorIndex, [this](Database::PlanetGenerator& generatorData)
		{
			nlohmann::json* value = &generatorData.properties;
			Nz::SplitString(m_propertyName, ".", [&](std::string_view part)
			{
				value = &(*value)[part];
				return true;
			});

			m_oldValue = *value;
			*value = EntityClass::PropertyToJson(m_newValue);
			return SystemEditionState::PlanetGeneratorInvalidation::Properties;
		});
	}

	void UpdateGeneratorPropertyAction::Revert(SystemEditionState& systemEdition)
	{
		systemEdition.UpdatePlanetGenerator(m_planetUuid, m_generatorIndex, [this](Database::PlanetGenerator& generatorData)
		{
			nlohmann::json* value = &generatorData.properties;
			Nz::SplitString(m_propertyName, ".", [&](std::string_view part)
			{
				value = &(*value)[part];
				return true;
			});

			*value = m_oldValue;
			return SystemEditionState::PlanetGeneratorInvalidation::Properties;
		});
	}

	bool UpdateGeneratorPropertyAction::MergeImpl(const EditorActionBase& other)
	{
		if (!UpdateGeneratorAction::MergeImpl(other))
			return false;

		const UpdateGeneratorPropertyAction& updatePropertyAction = Nz::SafeCast<const UpdateGeneratorPropertyAction&>(other);
		if (m_propertyName != updatePropertyAction.m_propertyName)
			return false;

		m_newValue = updatePropertyAction.m_newValue;
		return true;
	}


	UpdateGeneratorScriptAction::UpdateGeneratorScriptAction(Nz::UInt32 actionIndex, Nz::Uuid planetUuid, std::size_t generatorIndex, std::string script) :
	UpdateGeneratorAction("update_generator_script", actionIndex, "Update generator script", planetUuid, generatorIndex),
	m_script(std::move(script))
	{
	}

	void UpdateGeneratorScriptAction::Apply(SystemEditionState& systemEdition)
	{
		systemEdition.UpdatePlanetGenerator(m_planetUuid, m_generatorIndex, [this](Database::PlanetGenerator& generatorData)
		{
			m_previousScript = std::move(generatorData.scriptName);
			generatorData.scriptName = m_script;
			return SystemEditionState::PlanetGeneratorInvalidation::Script;
		});
	}

	void UpdateGeneratorScriptAction::Revert(SystemEditionState& systemEdition)
	{
		systemEdition.UpdatePlanetGenerator(m_planetUuid, m_generatorIndex, [this](Database::PlanetGenerator& generatorData)
		{
			generatorData.scriptName = std::move(m_previousScript);
			return SystemEditionState::PlanetGeneratorInvalidation::Script;
		});
	}

	bool UpdateGeneratorScriptAction::MergeImpl(const EditorActionBase& other)
	{
		if (!UpdateGeneratorAction::MergeImpl(other))
			return false;

		const UpdateGeneratorScriptAction& updateGeneratorAction = Nz::SafeCast<const UpdateGeneratorScriptAction&>(other);
		m_script = updateGeneratorAction.m_script;

		return true;
	}
}
