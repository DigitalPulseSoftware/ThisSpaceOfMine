// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#pragma once

#ifndef TSOM_SERVERLIB_LOGGER_HPP
#define TSOM_SERVERLIB_LOGGER_HPP

#include <ServerLib/Export.hpp>
#include <spdlog/spdlog.h>
#include <memory>

namespace tsom
{
	TSOM_SERVERLIB_API void SetupServerLogger(const std::shared_ptr<spdlog::logger>& logger);
}

#include <ServerLib/Logger.inl>

#endif // TSOM_SERVERLIB_LOGGER_HPP
