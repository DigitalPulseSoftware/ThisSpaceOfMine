// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#include <ClientLib/GpuTransferAppComponent.hpp>
#include <ClientLib/ClientConfigs.hpp>
#include <CommonLib/ConfigFile.hpp>
#include <Nazara/Renderer/GpuDevice.hpp>
#include <NazaraUtils/StackVector.hpp>

namespace tsom
{
	GpuTransferAppComponent::GpuTransferAppComponent(Nz::ApplicationBase& app, ConfigFile& configFile, Nz::GpuDevice& gpuDevice) :
	ApplicationComponent(app),
	m_broadcastTimer(Nz::Time::Zero()),
	m_gpuDevice(gpuDevice)
	{
		bool enableMultithreadTransfers = configFile.GetBoolValue(Config::Graphics_EnableMultithreadTransfers);

		m_isMultithreadingAllowed = m_gpuDevice.GetDeviceInfo().features.multiThreading && enableMultithreadTransfers;
	}

	Nz::GpuAsyncCommands& GpuTransferAppComponent::GetThreadAsyncCommands()
	{
		std::unique_ptr<Nz::GpuAsyncCommands>& asyncCommands = m_asyncCommands.GetOrCreate();
		if (!asyncCommands)
			asyncCommands = m_gpuDevice.InstantiateAsyncCommands(Nz::QueueType::Transfer);

		return *asyncCommands;
	}

	void GpuTransferAppComponent::Update(Nz::Time elapsedTime)
	{
		m_broadcastTimer -= elapsedTime;
		if (m_broadcastTimer >= Nz::Time::Zero())
			return;

		m_broadcastTimer = Nz::Time::Milliseconds(100);

		std::unique_lock lock(m_mutex);
		if (m_isMultithreadingAllowed)
		{
			Nz::HybridVector<std::unique_ptr<Nz::GpuAsyncCommands>, 64> asyncCommands;

			m_asyncCommands.Iterate([&](std::thread::id /*threadId*/, std::unique_ptr<Nz::GpuAsyncCommands>& asyncCommand)
			{
				if (asyncCommand)
				{
					asyncCommands.emplace_back(std::move(asyncCommand));
					asyncCommand.reset();
				}
			});

			if (!asyncCommands.empty())
				m_gpuDevice.SubmitAsyncCommands(std::span(asyncCommands.begin(), asyncCommands.end()));
		}
		else if (!m_sequentialTransfers.empty())
		{
			std::unique_ptr<Nz::GpuAsyncCommands> asyncCommands = m_gpuDevice.InstantiateAsyncCommands(Nz::QueueType::Transfer);
			for (auto& callback : m_sequentialTransfers)
				callback(*asyncCommands);

			m_sequentialTransfers.clear();

			m_gpuDevice.SubmitAsyncCommands(std::move(asyncCommands));
		}
	}
}
