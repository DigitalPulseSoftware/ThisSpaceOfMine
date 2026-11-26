// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#pragma once

#ifndef TSOM_CLIENTLIB_GPUTRANSFERAPPCOMPONENT_HPP
#define TSOM_CLIENTLIB_GPUTRANSFERAPPCOMPONENT_HPP

#include <ClientLib/Export.hpp>
#include <Nazara/Core/ApplicationComponent.hpp>
#include <Nazara/Core/ThreadLocalData.hpp>
#include <NazaraUtils/FunctionRef.hpp>
#include <mutex>
#include <vector>

namespace Nz
{
	class GpuAsyncCommands;
	class GpuDevice;
}

namespace tsom
{
	class ConfigFile;

	class TSOM_CLIENTLIB_API GpuTransferAppComponent : public Nz::ApplicationComponent
	{
		public:
			inline GpuTransferAppComponent(Nz::ApplicationBase& app, ConfigFile& configFile, Nz::GpuDevice& gpuDevice);

			template<typename F> void RecordAsyncCommands(F&& callback);

		private:
			Nz::GpuAsyncCommands& GetThreadAsyncCommands();
			void Update(Nz::Time elapsedTime) override;

			std::mutex m_mutex;
			std::vector<std::function<void(Nz::GpuAsyncCommands& asyncTransfer)>> m_sequentialTransfers;
			Nz::ThreadLocalData<std::unique_ptr<Nz::GpuAsyncCommands>> m_asyncCommands;
			Nz::Time m_broadcastTimer;
			Nz::GpuDevice& m_gpuDevice;
			bool m_isMultithreadingAllowed;
	};
}

#include <ClientLib/GpuTransferAppComponent.inl>

#endif // TSOM_CLIENTLIB_GPUTRANSFERAPPCOMPONENT_HPP
