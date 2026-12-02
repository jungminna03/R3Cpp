// R3Cpp - Siv3D adapter (optional). Requires OpenSiv3D (https://github.com/Siv3D/OpenSiv3D).
// Copyright (c) 2026 jungminna03. MIT License.
//
//   #include <Siv3D.hpp>
//   #include <R3/Siv3D.hpp>
//
//   void Main()
//   {
//       R3::Siv3D::Setup();                 // frame + time providers for R3 / UniTask, diagnostics
//       {
//           Game game;
//           while (System::Update())
//           {
//               R3::Siv3D::Update();        // once per frame: time += Scene::DeltaTime(), then one frame
//               ...
//           }
//       }
//       R3::Siv3D::Shutdown();              // release providers, write the diagnostics report
//   }
#pragma once

#include <Siv3D.hpp>
#include "R3.hpp"

namespace R3::Siv3D
{
	struct Providers
	{
		std::shared_ptr<ManualFrameProvider> frameProvider;
		std::shared_ptr<ManualTimeProvider> timeProvider;
	};

	inline Providers& GetProviders()
	{
		static Providers providers;
		return providers;
	}

	// Creates the providers, makes them ObservableSystem's defaults, and starts the built-in diagnostics
	// (Debug: on by default, writes R3CppReport.txt at exit. Pass options to change that).
	inline void Setup(const DiagnosticsOptions& diagnostics = {})
	{
		Providers& providers = GetProviders();
		providers.frameProvider = std::make_shared<ManualFrameProvider>();
		providers.timeProvider = std::make_shared<ManualTimeProvider>();
		ObservableSystem::DefaultFrameProvider(providers.frameProvider);
		ObservableSystem::DefaultTimeProvider(providers.timeProvider);
		Diagnostics::Start(diagnostics);
	}

	// Call once per frame, right after System::Update(): timers fire first, then frame work (EveryUpdate, UniTask::Yield ...).
	inline void Update()
	{
		Providers& providers = GetProviders();
		if (!providers.frameProvider)
		{
			Setup();
		}
		providers.timeProvider->Advance(TimeSpan{ s3d::Scene::DeltaTime() });
		providers.frameProvider->Advance();
	}

	// Call once when the game ends (after your game objects are destroyed): releases the providers and everything they still
	// hold (disposed frame work waiting for its next frame, pending timers), then writes the diagnostics report.
	// This makes the report's leak check exact: whatever is still alive afterwards is really leaked.
	inline void Shutdown()
	{
		ObservableSystem::DefaultFrameProvider(nullptr);
		ObservableSystem::DefaultTimeProvider(nullptr);
		GetProviders() = Providers{};
		Diagnostics::Stop();
	}

	// Emits every frame in which input.down() is true. Works with s3d::Input and s3d::InputGroup.
	template <class InputLike>
	Observable<Unit> EveryDown(InputLike input, CancellationToken cancellationToken = {})
	{
		return Observable<>::EveryUpdate(std::move(cancellationToken)).Where([input](const Unit&) { return input.down(); });
	}

	// Emits every frame in which input.up() is true.
	template <class InputLike>
	Observable<Unit> EveryUp(InputLike input, CancellationToken cancellationToken = {})
	{
		return Observable<>::EveryUpdate(std::move(cancellationToken)).Where([input](const Unit&) { return input.up(); });
	}
}
