// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#include <CommonLib/Logger.hpp>

namespace tsom
{
	void SetupSharedLogger(const std::shared_ptr<spdlog::logger>& logger)
	{
        // This function exists because of DLL boundaries, to put the same spdlog logger in all dynamic libraries
		spdlog::set_default_logger(logger);
	}
}
