// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#pragma once

#ifndef TSOM_COMMONLIB_LOGGER_HPP
#define TSOM_COMMONLIB_LOGGER_HPP

#include <CommonLib/Export.hpp>
#include <spdlog/spdlog.h>
#include <memory>

namespace tsom
{
	TSOM_COMMONLIB_API void SetupSharedLogger(const std::shared_ptr<spdlog::logger>& logger);
}

#include <CommonLib/Logger.inl>

#endif // TSOM_COMMONLIB_LOGGER_HPP
