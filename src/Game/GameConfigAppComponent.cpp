// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#include <Game/GameConfigAppComponent.hpp>
#include <ClientLib/ClientConfigs.hpp>
#include <CommonLib/CommonConfigs.hpp>
#include <CommonLib/InternalConstants.hpp>
#include <CommonLib/Version.hpp>
#include <Game/GameConfigs.hpp>
#include <Nazara/Core/SystemDirectory.hpp>
#include <NazaraUtils/PathUtils.hpp>
#include <spdlog/spdlog.h>

namespace tsom
{
	GameConfigFile::GameConfigFile()
	{
		RegisterBoolOption(Config::Api_DevMode, false);
		RegisterStringOption(Config::Api_Url);

		RegisterStringOption(Config::Menu_Login, "Mingebag", [](std::string value) -> Nz::Result<std::string, std::string>
		{
			if (value.empty())
				return Nz::Err("name cannot be empty");

			if (value.size() > 32)
				return Nz::Err("name is too long");

			return Nz::Ok(std::move(value));
		});

		RegisterStringOption(Config::Menu_ServerAddress, "tsom.digitalpulse.software");

		RegisterFloatOption(Config::Input_MouseSensitivity, 0.0, 1.0, 0.3);

		RegisterStringOption(Config::Player_Token, "", [](std::string value) -> Nz::Result<std::string, std::string>
		{
			if (value.size() > 64)
				return Nz::Err("Invalid token");

			return Nz::Ok(std::move(value));
		});

		RegisterIntegerOption(Config::Server_Port, 1, 0xFFFF, 29536);

		RegisterFloatOption(Config::Chunk_NormalSmoothAngle, 0.0, 180.0, 60.0);
		RegisterIntegerOption(Config::Chunk_MinLevelOfDetail, 0, Nz::SafeCaster(Constants::MaxChunkLevelOfDetail), 0);

		RegisterBoolOption(Config::Graphics_EnableBloom, true);
		RegisterBoolOption(Config::Graphics_EnableMultithreadTransfers, true);

		RegisterIntegerOption(Config::Graphics_SunShadowMapSize, 128, 4096, 1024, [](long long shadowMapSize) -> Nz::Result<long long, std::string>
		{
			if (!Nz::IsPow2(shadowMapSize))
				return Nz::Err("Shadow map size must be a power of two");

			return Nz::Ok(shadowMapSize);
		});

		RegisterIntegerOption(Config::Graphics_FPSLimit, -1, 1000, -1);

		RegisterIntegerOption(Config::Screenshot_Height, 1, 16384, 2160);
		RegisterIntegerOption(Config::Screenshot_Width, 1, 16384, 3840);
	}

	std::filesystem::path GameConfigFile::GetPath()
	{
		Nz::Result appDir = Nz::GetApplicationDirectory(Nz::ApplicationDirectory::Config, "ThisSpaceOfMine");
		if (!appDir)
		{
			spdlog::error("failed to get application directory: {}", appDir.GetError());
			return {};
		}

		// Create if it doesn't exist
		std::filesystem::create_directories(appDir.GetValue());

		return appDir.GetValue() / Nz::Utf8Path(GameConfigFile::FileName);
	}

	GameConfigAppComponent::GameConfigAppComponent(Nz::ApplicationBase& app) :
	ApplicationComponent(app)
	{
		std::filesystem::path configPath;
		if (IsDevVersion())
		{
			configPath = Nz::Utf8Path(GameConfigFile::FileName);
			if (!std::filesystem::is_regular_file(configPath))
				configPath.clear();
		}

		if (configPath.empty())
		{
			configPath = GameConfigFile::GetPath();
			if (!configPath.empty())
			{
				// In previous versions the gameconfig.lua file was stored next to the application
				if (!std::filesystem::exists(configPath))
				{
					std::filesystem::path prevConfigPath = Nz::Utf8Path(GameConfigFile::FileName);
					if (std::filesystem::is_regular_file(prevConfigPath))
						std::filesystem::rename(prevConfigPath, configPath);
				}
			}
		}

		if (!std::filesystem::is_regular_file(configPath))
		{
			// Load gameconfig.lua.default if config file is missing
			std::filesystem::path defaultConfigPath = Nz::Utf8Path(GameConfigFile::FileName);
			defaultConfigPath.replace_extension(Nz::Utf8Path(".lua.default"));
			if (std::filesystem::is_regular_file(defaultConfigPath))
				configPath = std::move(defaultConfigPath);
		}

		if (!m_configFile.LoadFromFile(configPath))
			spdlog::error("failed to load game config");
	}

	void GameConfigAppComponent::Save()
	{
		std::filesystem::path configPath;
		if (!IsDevVersion())
			configPath = GameConfigFile::GetPath();

		if (configPath.empty())
			configPath = Nz::Utf8Path(GameConfigFile::FileName);

		if (!m_configFile.SaveToFile(configPath))
			spdlog::error("failed to save game config");
	}
}
