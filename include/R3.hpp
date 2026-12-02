// R3Cpp - C++ port of Cysharp/R3 (https://github.com/Cysharp/R3) and the UniTask model (https://github.com/Cysharp/UniTask)
// Copyright (c) 2024 Cysharp, Inc. / Copyright (c) 2026 jungminna03. MIT License.
//
// #include <R3.hpp> brings in everything (except the optional Siv3D adapter: #include <R3/Siv3D.hpp>).
#pragma once

#include "R3/Version.hpp"
#include "R3/Unit.hpp"
#include "R3/Result.hpp"
#include "R3/Exceptions.hpp"
#include "R3/Disposable.hpp"
#include "R3/CompositeDisposable.hpp"
#include "R3/CancellationToken.hpp"
#include "R3/TimeProvider.hpp"
#include "R3/FrameProvider.hpp"
#include "R3/ObservableSystem.hpp"
#include "R3/Tasks/UniTask.hpp"
#include "R3/Observer.hpp"
#include "R3/Observable.hpp"
#include "R3/Subject.hpp"
#include "R3/ReactiveProperty.hpp"
#include "R3/Diagnostics.hpp"
