// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#pragma once

#ifndef TSOM_CLIENTLIB_LOGGER_HPP
#define TSOM_CLIENTLIB_LOGGER_HPP

#include <ClientLib/Export.hpp>
#include <spdlog/spdlog.h>
#include <memory>

namespace tsom
{
	TSOM_CLIENTLIB_API void SetupClientLogger(const std::shared_ptr<spdlog::logger>& logger);
}

#include <ClientLib/Logger.inl>

#endif // TSOM_CLIENTLIB_LOGGER_HPP
