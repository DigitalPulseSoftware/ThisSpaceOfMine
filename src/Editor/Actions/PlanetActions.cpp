// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#include <Editor/Actions/PlanetActions.hpp>
#include <CommonLib/Utility/JsonSerialization.hpp>
#include <CommonLib/Utility/RandomNumberGenerator.hpp>
#include <Editor/SystemEditionState.hpp>

namespace tsom
{
	AddPlanetAction::AddPlanetAction(Nz::UInt32 actionIndex) :
	EditorActionBase("add_planet", actionIndex, "Add planet")
	{
		// Generate random values at construction to ensure predictability (undo => redo must generate the same planet)
		auto& rng = RandomNumberGenerator::GetThreadGenerator();
		m_planetPosition = Nz::Vector3d(rng.RandomFloat(-10000.0, 10000.0), rng.RandomFloat(-10000.0, 10000.0), rng.RandomFloat(-10000.0, 10000.0));
		m_planetSeed = rng.RandomInteger<Nz::UInt32>(0, 0xFFFFFFFF);
		m_planetUuid = Nz::Uuid::Generate();
	}

	void AddPlanetAction::Apply(SystemEditionState& systemEdition)
	{
		FullPlanetDatabase fullPlanetDatabase;

		// Fill some default values
		fullPlanetDatabase.planetData.chunkCount = Nz::Vector3ui32(8);
		fullPlanetDatabase.planetData.position = m_planetPosition;
		fullPlanetDatabase.planetData.type = "round_cube_planet";
		fullPlanetDatabase.planetData.properties = nlohmann::json{
			{ "BlockSize", 0.5f },
			{ "Gravity", 9.81f },
			{ "Atmosphere", nlohmann::json{
				{ "Shape", "RoundCube" },
				{ "ShapeSettings", Nz::Vector4f(20.f, 20.f, 20.f, 16.f) },
				{ "MaxHeight", 120.f },
				{ "ScatteringStrength", 0.5f },
				{ "WaveLengths", Nz::Vector3f(700.0f, 530.0f, 440.0f) },
				{ "MieHeight", 5.0f },
				{ "DensityFalloff", 20.0f }
			} }
		};
		fullPlanetDatabase.planetData.uniqueId = m_planetUuid;

		fullPlanetDatabase.planetGenerators.push_back({
			.id = 1,
			.label = "Default",
			.scriptName = "bob",
			.properties = nlohmann::json{
				{ "MaxHeight", 65.f },
				{ "Seed", m_planetSeed }
			}
		});

		systemEdition.AddPlanet(std::move(fullPlanetDatabase));
	}

	void AddPlanetAction::Revert(SystemEditionState& systemEdition)
	{
		systemEdition.RemovePlanet(m_planetUuid);
	}


	RemovePlanetAction::RemovePlanetAction(Nz::UInt32 actionIndex, Nz::Uuid planetUuid) :
	EditorActionBase("remove_planet", actionIndex, "Remove planet"),
	m_planetUuid(planetUuid)
	{
	}

	void RemovePlanetAction::Apply(SystemEditionState& systemEdition)
	{
		systemEdition.RemovePlanet(m_planetUuid, [this](FullPlanetDatabase&& planetDatabase)
		{
			m_removedPlanet = std::move(planetDatabase);
		});
	}

	void RemovePlanetAction::Revert(SystemEditionState& systemEdition)
	{
		systemEdition.AddPlanet(std::move(m_removedPlanet));
	}

	UpdatePlanetAction::UpdatePlanetAction(std::string_view id, Nz::UInt32 actionIndex, std::string_view name, Nz::Uuid planetUuid) :
	EditorActionBase(id, actionIndex, name),
	m_planetUuid(planetUuid)
	{
	}

	bool UpdatePlanetAction::MergeImpl(const EditorActionBase& other)
	{
		const UpdatePlanetAction& updateGeneratorAction = Nz::SafeCast<const UpdatePlanetAction&>(other);
		if (m_planetUuid != updateGeneratorAction.m_planetUuid)
			return false;

		return true;
	}


	MovePlanetAction::MovePlanetAction(Nz::UInt32 actionIndex, Nz::Uuid planetUuid, const Nz::Vector3d& translation) :
	UpdatePlanetAction("move_planet", actionIndex, "Move planet", planetUuid),
	m_translation(translation)
	{
	}

	void MovePlanetAction::Apply(SystemEditionState& systemEdition)
	{
		systemEdition.UpdatePlanet(m_planetUuid, [this](Database::Planet& planetData)
		{
			planetData.position += m_translation;
			return SystemEditionState::PlanetInvalidation::Transform;
		});
	}

	void MovePlanetAction::Revert(SystemEditionState& systemEdition)
	{
		systemEdition.UpdatePlanet(m_planetUuid, [this](Database::Planet& planetData)
		{
			planetData.position -= m_translation;
			return SystemEditionState::PlanetInvalidation::Transform;
		});
	}

	bool MovePlanetAction::MergeImpl(const EditorActionBase& other)
	{
		if (!UpdatePlanetAction::MergeImpl(other))
			return false;

		m_translation += Nz::SafeCast<const MovePlanetAction&>(other).m_translation;
		return true;
	}

	UpdatePlanetChunkCountAction::UpdatePlanetChunkCountAction(Nz::UInt32 actionIndex, Nz::Uuid planetUuid, const Nz::Vector3ui32& chunkCount) :
	UpdatePlanetAction("update_planet_chunk_count", actionIndex, "Update planet chunk count", planetUuid),
	m_newChunkCount(chunkCount)
	{
	}

	void UpdatePlanetChunkCountAction::Apply(SystemEditionState& systemEdition)
	{
		systemEdition.UpdatePlanet(m_planetUuid, [this](Database::Planet& planetData)
		{
			m_oldChunkCount = planetData.chunkCount;
			planetData.chunkCount = m_newChunkCount;
			return SystemEditionState::PlanetInvalidation::ChunkCount;
		});
	}

	void UpdatePlanetChunkCountAction::Revert(SystemEditionState& systemEdition)
	{
		systemEdition.UpdatePlanet(m_planetUuid, [this](Database::Planet& planetData)
		{
			planetData.chunkCount = m_oldChunkCount;
			return SystemEditionState::PlanetInvalidation::ChunkCount;
		});
	}

	bool UpdatePlanetChunkCountAction::MergeImpl(const EditorActionBase& other)
	{
		if (!UpdatePlanetAction::MergeImpl(other))
			return false;

		const UpdatePlanetChunkCountAction& updateChunkCountAction = Nz::SafeCast<const UpdatePlanetChunkCountAction&>(other);
		m_newChunkCount = updateChunkCountAction.m_newChunkCount;

		return true;
	}



	UpdatePlanetNameAction::UpdatePlanetNameAction(Nz::UInt32 actionIndex, Nz::Uuid planetUuid, std::string newName) :
	UpdatePlanetAction("update_planet_name", actionIndex, "Update planet name", planetUuid),
	m_newName(std::move(newName))
	{
	}

	void UpdatePlanetNameAction::Apply(SystemEditionState& systemEdition)
	{
		systemEdition.UpdatePlanet(m_planetUuid, [this](Database::Planet& planetData)
		{
			m_oldName = std::move(planetData.name);
			planetData.name = m_newName;
			return SystemEditionState::PlanetInvalidation::Name;
		});
	}

	void UpdatePlanetNameAction::Revert(SystemEditionState& systemEdition)
	{
		systemEdition.UpdatePlanet(m_planetUuid, [this](Database::Planet& planetData)
		{
			planetData.name = m_oldName;
			return SystemEditionState::PlanetInvalidation::Name;
		});
	}

	bool UpdatePlanetNameAction::MergeImpl(const EditorActionBase& other)
	{
		if (!UpdatePlanetAction::MergeImpl(other))
			return false;

		const UpdatePlanetNameAction& updateNameAction = Nz::SafeCast<const UpdatePlanetNameAction&>(other);
		m_newName = updateNameAction.m_newName;

		return true;
	}



	UpdatePlanetPropertyAction::UpdatePlanetPropertyAction(Nz::UInt32 actionIndex, Nz::Uuid planetUuid, std::string propertyName, EntityProperty propertyValue) :
	UpdatePlanetAction("update_planet_property", actionIndex, "Update planet property " + propertyName, planetUuid),
	m_propertyName(std::move(propertyName)),
	m_newValue(std::move(propertyValue))
	{
	}

	void UpdatePlanetPropertyAction::Apply(SystemEditionState& systemEdition)
	{
		systemEdition.UpdatePlanet(m_planetUuid, [this](Database::Planet& planetData)
		{
			nlohmann::json* value = &planetData.properties;
			Nz::SplitString(m_propertyName, ".", [&](std::string_view part)
			{
				value = &(*value)[part];
				return true;
			});

			m_oldValue = *value;
			*value = EntityClass::PropertyToJson(m_newValue);
			return SystemEditionState::PlanetInvalidation::Properties;
		});
	}

	void UpdatePlanetPropertyAction::Revert(SystemEditionState& systemEdition)
	{
		systemEdition.UpdatePlanet(m_planetUuid, [this](Database::Planet& planetData)
		{
			nlohmann::json* value = &planetData.properties;
			Nz::SplitString(m_propertyName, ".", [&](std::string_view part)
			{
				value = &(*value)[part];
				return true;
			});

			*value = m_oldValue;
			return SystemEditionState::PlanetInvalidation::Properties;
		});
	}

	bool UpdatePlanetPropertyAction::MergeImpl(const EditorActionBase& other)
	{
		if (!UpdatePlanetAction::MergeImpl(other))
			return false;

		const UpdatePlanetPropertyAction& updatePropertyAction = Nz::SafeCast<const UpdatePlanetPropertyAction&>(other);

		if (m_propertyName != updatePropertyAction.m_propertyName)
			return false;

		m_newValue = updatePropertyAction.m_newValue;
		return true;
	}
}
