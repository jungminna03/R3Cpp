// R3Cpp - built-in diagnostics: self-check, benchmark, live counters, and a readable .txt report.
// Copyright (c) 2026 jungminna03. MIT License.
//
//   R3::Diagnostics::Start();            // Debug: on (self-check + benchmark now, counters until exit). Release: off.
//   R3::Diagnostics::Start({ .enabled = true, .language = R3::DiagnosticsLanguage::Korean });  // force on, Korean report
//   ...
//   // At exit (or R3::Diagnostics::Stop()) the report is written to R3CppReport.txt.
//
// What the report contains:
//   [1] summary  [2] memory (R3 objects by category: alive / peak / bytes)  [3] speed (cost per frame, timers, OnNext)
//   [4] safety (unhandled / unobserved exceptions, disposed-object use)  [5] self-check results  [6] benchmark (+ change vs last run)
#pragma once

#include <cstdio>
#include <ctime>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include "R3/Internal/DiagnosticsCore.hpp"
#include "R3/Internal/DiagnosticsText.hpp"
#include "R3/Observable.hpp"
#include "R3/ReactiveProperty.hpp"
#include "R3/Subject.hpp"
#include "R3/Version.hpp"

#if defined(NDEBUG)
#define R3CPP_DIAGNOSTICS_DEFAULT_ENABLED false
#else
#define R3CPP_DIAGNOSTICS_DEFAULT_ENABLED true
#endif

namespace R3
{
	struct DiagnosticsOptions
	{
		bool enabled = R3CPP_DIAGNOSTICS_DEFAULT_ENABLED; // Debug: true, Release: false
		bool runSelfCheck = true;                         // at Start()
		bool runBenchmark = true;                         // at Start()
		bool writeReportOnExit = true;                    // at Stop() / program exit
		std::string reportPath = "R3CppReport.txt";
		std::string historyPath = "R3CppBenchmarkHistory.txt"; // one line per run, used for "vs last run"
		DiagnosticsLanguage language = DiagnosticsLanguage::English;
		double benchmarkScale = 1.0; // multiplies benchmark iteration counts
	};

	class Diagnostics
	{
	public:
		struct CheckResult
		{
			std::string name;
			bool passed = false;
			std::string message;
		};

		struct BenchmarkResult
		{
			std::string name;
			std::int64_t operations = 0;
			double milliseconds = 0;
			std::int64_t peakBytes = 0;
			std::int64_t allocations = 0;

			double OperationsPerSecond() const { return milliseconds > 0 ? operations / (milliseconds / 1000.0) : 0; }
		};

		// Starts diagnostics with the options (does nothing but remember them when options.enabled is false).
		static void Start(const DiagnosticsOptions& options = {})
		{
			State& state = GetState();
			state.options = options;
			state.started = true;
			state.reportWritten = false;
			ExitGuard();
			if (!options.enabled)
			{
				Detail::DiagnosticsData().enabled = false;
				return;
			}

			ResetCountersKeepAlive();
			Detail::DiagnosticsData().enabled = true;

			if (options.runSelfCheck)
			{
				state.checks = RunSelfCheck();
			}
			if (options.runBenchmark)
			{
				state.benchmarks = RunBenchmark(options.benchmarkScale);
				state.previousBenchmarks = ReadLastHistory(options.historyPath);
				AppendHistory(options.historyPath, state.benchmarks);
			}

			// The game's numbers start now (self-check / benchmark objects are gone).
			ResetCountersKeepAlive();
		}

		static bool IsEnabled() noexcept { return Detail::DiagnosticsEnabled(); }

		static const DiagnosticsOptions& Options() noexcept { return GetState().options; }
		static const std::vector<CheckResult>& SelfCheckResults() noexcept { return GetState().checks; }
		static const std::vector<BenchmarkResult>& BenchmarkResults() noexcept { return GetState().benchmarks; }

		// Writes the report now (to options.reportPath). Returns the text.
		static std::string WriteReport()
		{
			const std::string text = BuildReport();
			std::ofstream file{ GetState().options.reportPath, std::ios::binary | std::ios::trunc };
			if (file)
			{
				file << text;
			}
			GetState().reportWritten = true;
			return text;
		}

		// Writes the report (if writeReportOnExit) and stops counting. Called automatically at program exit.
		static void Stop()
		{
			State& state = GetState();
			if (!state.started)
			{
				return;
			}
			if (state.options.enabled && state.options.writeReportOnExit && !state.reportWritten)
			{
				WriteReport();
			}
			Detail::DiagnosticsData().enabled = false;
			state.started = false;
		}

		// ---- the built-in checks (also usable from tests) ----

		static std::vector<CheckResult> RunSelfCheck();
		static std::vector<BenchmarkResult> RunBenchmark(double scale = 1.0);
		static std::string BuildReport();

	private:
		struct State
		{
			DiagnosticsOptions options;
			bool started = false;
			bool reportWritten = false;
			std::vector<CheckResult> checks;
			std::vector<BenchmarkResult> benchmarks;
			std::vector<std::pair<std::string, double>> previousBenchmarks; // name -> ops/s of the last run (same build type)
		};

		static State& GetState()
		{
			static State state;
			return state;
		}

		// Zeroes every counter but keeps the number of objects that are alive right now (they will be freed later).
		static void ResetCountersKeepAlive()
		{
			Detail::DiagnosticsState& data = Detail::DiagnosticsData();
			Detail::DiagnosticsState fresh{};
			fresh.enabled = data.enabled;
			fresh.categories = data.categories;
			for (auto& category : fresh.categories)
			{
				category.peakCount = category.liveCount;
				category.peakBytes = category.liveBytes;
				category.createdCount = 0;
			}
			fresh.liveBytes = data.liveBytes;
			fresh.peakBytes = data.liveBytes;
			data = fresh;
		}

		static void ExitGuard()
		{
			struct Guard
			{
				~Guard() { Diagnostics::Stop(); }
			};
			static Guard guard;
		}

		static const char* BuildName()
		{
#if defined(NDEBUG)
			return "Release";
#else
			return "Debug";
#endif
		}

		static std::vector<std::pair<std::string, double>> ReadLastHistory(const std::string& path);
		static void AppendHistory(const std::string& path, const std::vector<BenchmarkResult>& results);
	};

	namespace Detail
	{
		inline std::string FormatCount(std::int64_t value)
		{
			std::string digits = std::to_string(value < 0 ? -value : value);
			std::string out;
			int counter = 0;
			for (auto it = digits.rbegin(); it != digits.rend(); ++it)
			{
				if (counter != 0 && counter % 3 == 0)
				{
					out.insert(out.begin(), ',');
				}
				out.insert(out.begin(), *it);
				++counter;
			}
			return value < 0 ? "-" + out : out;
		}

		inline std::string FormatBytes(std::int64_t bytes)
		{
			char buffer[64];
			if (bytes < 1024)
			{
				std::snprintf(buffer, sizeof(buffer), "%lld B", static_cast<long long>(bytes));
			}
			else if (bytes < 1024 * 1024)
			{
				std::snprintf(buffer, sizeof(buffer), "%.1f KB", bytes / 1024.0);
			}
			else
			{
				std::snprintf(buffer, sizeof(buffer), "%.2f MB", bytes / (1024.0 * 1024.0));
			}
			return buffer;
		}

		inline std::string FormatRate(double perSecond)
		{
			char buffer[64];
			if (perSecond >= 1'000'000)
			{
				std::snprintf(buffer, sizeof(buffer), "%.2f M/s", perSecond / 1'000'000);
			}
			else if (perSecond >= 1'000)
			{
				std::snprintf(buffer, sizeof(buffer), "%.1f K/s", perSecond / 1'000);
			}
			else
			{
				std::snprintf(buffer, sizeof(buffer), "%.0f /s", perSecond);
			}
			return buffer;
		}

		inline std::string FormatDouble(double value, const char* format = "%.3f")
		{
			char buffer[64];
			std::snprintf(buffer, sizeof(buffer), format, value);
			return buffer;
		}

		// Width on screen in a monospace font: CJK / Hangul / full-width characters take two columns.
		inline std::size_t DisplayWidth(const std::string& text)
		{
			std::size_t width = 0;
			for (std::size_t i = 0; i < text.size();)
			{
				const unsigned char c = static_cast<unsigned char>(text[i]);
				std::uint32_t codePoint = c;
				std::size_t length = 1;
				if (c >= 0xF0)
				{
					length = 4;
					codePoint = c & 0x07;
				}
				else if (c >= 0xE0)
				{
					length = 3;
					codePoint = c & 0x0F;
				}
				else if (c >= 0xC0)
				{
					length = 2;
					codePoint = c & 0x1F;
				}
				for (std::size_t k = 1; k < length && i + k < text.size(); ++k)
				{
					codePoint = (codePoint << 6) | (static_cast<unsigned char>(text[i + k]) & 0x3F);
				}
				const bool wide = (codePoint >= 0x1100 && codePoint <= 0x115F) || (codePoint >= 0x2E80 && codePoint <= 0xA4CF)
					|| (codePoint >= 0xAC00 && codePoint <= 0xD7A3) || (codePoint >= 0xF900 && codePoint <= 0xFAFF)
					|| (codePoint >= 0xFF00 && codePoint <= 0xFF60) || (codePoint >= 0xFFE0 && codePoint <= 0xFFE6);
				width += wide ? 2 : 1;
				i += length;
			}
			return width;
		}

		inline std::string PadRight(const std::string& text, std::size_t width)
		{
			const std::size_t current = DisplayWidth(text);
			return current >= width ? text + " " : text + std::string(width - current, ' ');
		}

		inline std::string PadLeft(const std::string& text, std::size_t width)
		{
			const std::size_t current = DisplayWidth(text);
			return current >= width ? " " + text : std::string(width - current, ' ') + text;
		}

		inline std::string NowText()
		{
			const std::time_t now = std::time(nullptr);
			std::tm local{};
#if defined(_WIN32)
			localtime_s(&local, &now);
#else
			localtime_r(&now, &local);
#endif
			char buffer[64];
			std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", &local);
			return buffer;
		}

		using LiveSnapshot = std::array<std::int64_t, static_cast<int>(DiagnosticsCategory::Count)>;

		inline LiveSnapshot TakeLiveSnapshot()
		{
			LiveSnapshot snapshot{};
			for (int i = 0; i < static_cast<int>(DiagnosticsCategory::Count); ++i)
			{
				snapshot[i] = DiagnosticsData().categories[i].liveCount;
			}
			return snapshot;
		}

		inline std::string DescribeLeak(const LiveSnapshot& before, const LiveSnapshot& after)
		{
			static const char* names[] = { "Observers", "Observables", "Subscriptions", "FrameWork", "Timers", "UniTasks", "Other" };
			std::string message;
			for (int i = 0; i < static_cast<int>(DiagnosticsCategory::Count); ++i)
			{
				if (after[i] != before[i])
				{
					message += std::string{ names[i] } + " " + std::to_string(after[i] - before[i]) + " left; ";
				}
			}
			return message;
		}

		// Swaps in private providers and a capturing error handler for one self-check scenario.
		struct ScenarioScope
		{
			std::shared_ptr<ManualFrameProvider> frame = std::make_shared<ManualFrameProvider>();
			std::shared_ptr<ManualTimeProvider> time = std::make_shared<ManualTimeProvider>();
			std::shared_ptr<FrameProvider> savedFrame = ObservableSystem::DefaultFrameProvider();
			std::shared_ptr<TimeProvider> savedTime = ObservableSystem::DefaultTimeProvider();
			std::function<void(std::exception_ptr)> savedHandler = ObservableSystem::GetUnhandledExceptionHandler();
			std::vector<std::string> errors;

			ScenarioScope()
			{
				ObservableSystem::DefaultFrameProvider(frame);
				ObservableSystem::DefaultTimeProvider(time);
				ObservableSystem::RegisterUnhandledExceptionHandler([this](std::exception_ptr e) { errors.push_back(ExceptionMessage(e)); });
			}

			~ScenarioScope()
			{
				ObservableSystem::DefaultFrameProvider(savedFrame);
				ObservableSystem::DefaultTimeProvider(savedTime);
				ObservableSystem::RegisterUnhandledExceptionHandler(savedHandler);
			}
		};
	}

	inline std::vector<Diagnostics::CheckResult> Diagnostics::RunSelfCheck()
	{
		using Scenario = std::string (*)();
		struct Entry
		{
			const char* name;
			Scenario run;
		};

		// Each scenario returns "" when it behaves like R3, or what went wrong. Leaks are checked around each one.
		static const Entry scenarios[] = {
			{ "Subject: values reach subscribers, Dispose() stops them", +[]() -> std::string {
				Subject<int> subject;
				int a = 0, b = 0;
				Disposable first = subject.Subscribe([&](int x) { a += x; });
				subject.Subscribe([&](int x) { b += x; });
				subject.OnNext(1);
				first.Dispose();
				subject.OnNext(2);
				return (a == 1 && b == 3) ? "" : "unexpected values";
			} },
			{ "Subject: a subscriber can dispose itself inside OnNext", +[]() -> std::string {
				Subject<int> subject;
				int count = 0;
				Disposable self;
				self = subject.Subscribe([&](int) { ++count; self.Dispose(); });
				subject.OnNext(1);
				subject.OnNext(2);
				return count == 1 ? "" : "received after self-dispose";
			} },
			{ "Subject: subscribers added during OnNext skip the current value", +[]() -> std::string {
				Subject<int> subject;
				DisposableBag bag;
				int late = 0;
				bool added = false;
				subject.Subscribe([&](int) {
					if (!added)
					{
						added = true;
						subject.Subscribe([&](int x) { late += x; }).AddTo(bag);
					}
				}).AddTo(bag);
				subject.OnNext(1);
				subject.OnNext(10);
				return late == 10 ? "" : "late subscriber got the current value";
			} },
			{ "Operator chain (Where/Select/Take) frees everything after completion", +[]() -> std::string {
				Subject<int> subject;
				int sum = 0;
				subject.Where([](int x) { return x > 0; }).Select([](int x) { return x * 2; }).Take(2).Subscribe([&](int x) { sum += x; });
				subject.OnNext(1);
				subject.OnNext(2);
				subject.OnNext(3);
				return sum == 6 ? "" : "wrong values";
			} },
			{ "Subject destroyed without OnCompleted frees its observers", +[]() -> std::string {
				int completed = 0;
				{
					Subject<int> subject;
					subject.Select([](int x) { return x; }).Subscribe([](int) {}, [&] { ++completed; });
				}
				return completed == 0 ? "" : "observers were completed on destruction";
			} },
			{ "Exceptions in OnNext go to OnErrorResume and the stream continues", +[]() -> std::string {
				Detail::ScenarioScope scope;
				Subject<int> subject;
				int seen = 0;
				subject.Subscribe([&](int x) {
					if (x == 2)
					{
						throw std::runtime_error{ "expected" };
					}
					++seen;
				});
				subject.OnNext(1);
				subject.OnNext(2);
				subject.OnNext(3);
				return (seen == 2 && scope.errors.size() == 1) ? "" : "stream stopped or error lost";
			} },
			{ "Merge: a destroyed source does not end the merged stream; all freed at the end", +[]() -> std::string {
				Subject<int> alive;
				int received = 0;
				{
					Subject<int> dying;
					Observable<>::Merge(alive.AsObservable(), dying.AsObservable()).Select([](int x) { return x; }).Subscribe([&](int) { ++received; });
				}
				alive.OnNext(1);
				return received == 1 ? "" : "merged stream ended early";
			} },
			{ "Merge completes after all sources", +[]() -> std::string {
				Subject<int> a;
				Subject<int> b;
				int completed = 0;
				Observable<>::Merge(a.AsObservable(), b.AsObservable()).Subscribe([](int) {}, [&] { ++completed; });
				a.OnCompleted();
				const bool early = completed != 0;
				b.OnCompleted();
				return (!early && completed == 1) ? "" : "wrong completion";
			} },
			{ "EveryUpdate: Dispose() removes the frame work", +[]() -> std::string {
				Detail::ScenarioScope scope;
				int count = 0;
				Disposable d = Observable<>::EveryUpdate().Subscribe([&] { ++count; });
				scope.frame->Advance(2);
				d.Dispose();
				scope.frame->Advance(2);
				return (count == 2 && scope.frame->GetRegisteredCount() == 0) ? "" : "frame work kept running";
			} },
			{ "Timer: cancellation completes and releases the timer", +[]() -> std::string {
				Detail::ScenarioScope scope;
				CancellationTokenSource cts;
				int completed = 0;
				Observable<>::Timer(TimeSpan{ 10.0 }, cts.Token()).Subscribe([](Unit) {}, [&] { ++completed; });
				cts.Cancel();
				return (completed == 1 && scope.time->GetActiveTimerCount() == 0) ? "" : "timer not released";
			} },
			{ "UniTask: Delay + cancellation leaves no timers or tasks", +[]() -> std::string {
				Detail::ScenarioScope scope;
				CancellationTokenSource cts;
				bool canceled = false;
				auto task = [](CancellationToken ct, bool& flag) -> UniTask<> {
					try
					{
						co_await UniTask<>::Delay(TimeSpan{ 5.0 }, ct);
					}
					catch (const OperationCanceledException&)
					{
						flag = true;
					}
				}(cts.Token(), canceled);
				cts.Cancel();
				return (canceled && task.IsCompleted() && scope.time->GetActiveTimerCount() == 0) ? "" : "cancellation not delivered";
			} },
			{ "UniTask: exceptions reach the awaiter across frames", +[]() -> std::string {
				Detail::ScenarioScope scope;
				std::string caught;
				auto task = [](std::string& out) -> UniTask<> {
					auto inner = []() -> UniTask<> {
						co_await UniTask<>::Yield();
						throw std::runtime_error{ "inner" };
					};
					try
					{
						co_await inner();
					}
					catch (const std::runtime_error& e)
					{
						out = e.what();
					}
				}(caught);
				scope.frame->Advance();
				return (caught == "inner" && task.IsCompleted()) ? "" : "exception lost";
			} },
			{ "UniTask: never-completed tasks with AttachExternalCancellation / AsUniTask / WhenAll / WhenAny / Delay are freed", +[]() -> std::string {
				Detail::ScenarioScope scope;
				{
					UniTaskCompletionSource<int> never; // found in Project Arimu: a battle result still pending when the game quit
					CancellationTokenSource cts;
					auto attached = never.Task().AttachExternalCancellation(cts.Token());
					auto asVoid = never.Task().AsUniTask();
					auto all = UniTask<>::WhenAll(std::vector<UniTask<int>>{ never.Task() });
					auto any = UniTask<>::WhenAny(std::vector<UniTask<int>>{ never.Task() });
					auto delay = UniTask<>::Delay(TimeSpan{ 100.0 });
				}
				return ""; // the leak check around the scenario does the real work
			} },
			{ "FirstAsync: cancellation unsubscribes", +[]() -> std::string {
				Subject<int> subject;
				CancellationTokenSource cts;
				auto first = subject.FirstAsync(cts.Token());
				cts.Cancel();
				return (first.Status() == UniTaskStatus::Canceled && subject.ObserverCount() == 0) ? "" : "subscription left";
			} },
			{ "ReactiveProperty: sends current value, skips equal values", +[]() -> std::string {
				ReactiveProperty<int> property{ 1 };
				int notified = 0;
				property.Subscribe([&](int) { ++notified; });
				property.Value(1);
				property.Value(2);
				return notified == 2 ? "" : "wrong notification count";
			} },
		};

		std::vector<CheckResult> results;
		for (const Entry& scenario : scenarios)
		{
			CheckResult result;
			result.name = scenario.name;
			const Detail::LiveSnapshot before = Detail::TakeLiveSnapshot();
			try
			{
				result.message = scenario.run();
			}
			catch (...)
			{
				result.message = "threw: " + ExceptionMessage(std::current_exception());
			}
			const Detail::LiveSnapshot after = Detail::TakeLiveSnapshot();
			if (result.message.empty() && before != after)
			{
				result.message = "leak: " + Detail::DescribeLeak(before, after);
			}
			result.passed = result.message.empty();
			results.push_back(std::move(result));
		}
		return results;
	}

	inline std::vector<Diagnostics::BenchmarkResult> Diagnostics::RunBenchmark(double scale)
	{
		using Clock = std::chrono::steady_clock;
#if defined(NDEBUG)
		const double buildScale = 10.0;
#else
		const double buildScale = 1.0;
#endif
		const auto N = [&](int base) { return (std::max)(1, static_cast<int>(base * scale * buildScale)); };

		std::vector<BenchmarkResult> results;
		const auto measure = [&](const char* name, std::int64_t operations, const std::function<void()>& body) {
			Detail::DiagnosticsState& data = Detail::DiagnosticsData();
			const std::int64_t savedPeak = data.peakBytes;
			const std::int64_t startLive = data.liveBytes;
			const std::int64_t startAllocations = data.allocations;
			data.peakBytes = data.liveBytes;
			const auto start = Clock::now();
			body();
			const double ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
			BenchmarkResult result;
			result.name = name;
			result.operations = operations;
			result.milliseconds = ms;
			result.peakBytes = data.peakBytes - startLive;
			result.allocations = data.allocations - startAllocations;
			data.peakBytes = (std::max)(savedPeak, data.peakBytes);
			results.push_back(std::move(result));
		};

		{
			const int n = N(200'000);
			measure("Subject.OnNext (1 subscriber)", n, [n] {
				Subject<int> subject;
				std::int64_t sum = 0;
				subject.Subscribe([&](int x) { sum += x; });
				for (int i = 0; i < n; ++i)
				{
					subject.OnNext(i);
				}
			});
		}
		{
			const int n = N(20'000);
			measure("Subject.OnNext (10 subscribers)", static_cast<std::int64_t>(n) * 10, [n] {
				Subject<int> subject;
				std::int64_t sum = 0;
				for (int s = 0; s < 10; ++s)
				{
					subject.Subscribe([&](int x) { sum += x; });
				}
				for (int i = 0; i < n; ++i)
				{
					subject.OnNext(i);
				}
			});
		}
		{
			const int n = N(200'000);
			measure("Where -> Select -> Subscribe chain", n, [n] {
				Subject<int> subject;
				std::int64_t sum = 0;
				subject.Where([](int x) { return (x & 1) == 0; }).Select([](int x) { return x * 2; }).Subscribe([&](int x) { sum += x; });
				for (int i = 0; i < n; ++i)
				{
					subject.OnNext(i);
				}
			});
		}
		{
			const int n = N(50'000);
			measure("Subscribe + Dispose", n, [n] {
				Subject<int> subject;
				for (int i = 0; i < n; ++i)
				{
					subject.Where([](int) { return true; }).Subscribe([](int) {}).Dispose();
				}
			});
		}
		{
			const int subscribers = N(1'000);
			measure("EveryUpdate x subscribers x 100 frames", static_cast<std::int64_t>(subscribers) * 100, [subscribers] {
				Detail::ScenarioScope scope;
				std::int64_t count = 0;
				DisposableBag bag;
				for (int i = 0; i < subscribers; ++i)
				{
					Observable<>::EveryUpdate().Subscribe([&] { ++count; }).AddTo(bag);
				}
				scope.frame->Advance(100);
			});
		}
		{
			const int n = N(10'000);
			measure("UniTask: Yield then resume", n, [n] {
				Detail::ScenarioScope scope;
				int done = 0;
				const auto run = [](int& counter) -> UniTask<> {
					co_await UniTask<>::Yield();
					++counter;
				};
				for (int i = 0; i < n; ++i)
				{
					run(done).Forget();
				}
				scope.frame->Advance();
			});
		}
		{
			const int n = N(200'000);
			measure("ReactiveProperty.Value(set)", n, [n] {
				ReactiveProperty<int> property{ 0 };
				std::int64_t sum = 0;
				property.Subscribe([&](int x) { sum += x; });
				for (int i = 1; i <= n; ++i)
				{
					property.Value(i);
				}
			});
		}
		{
			const int n = N(2'000);
			measure("Timers: create + fire", n, [n] {
				Detail::ScenarioScope scope;
				int fired = 0;
				DisposableBag bag;
				for (int i = 0; i < n; ++i)
				{
					Observable<>::Timer(TimeSpan{ 0.001 * (i % 100) }).Subscribe([&](Unit) { ++fired; }).AddTo(bag);
				}
				scope.time->Advance(TimeSpan{ 1.0 });
			});
		}
		return results;
	}

	inline std::vector<std::pair<std::string, double>> Diagnostics::ReadLastHistory(const std::string& path)
	{
		std::ifstream file{ path };
		std::string line;
		std::string last;
		const std::string marker = std::string{ "|" } + BuildName() + "|";
		while (std::getline(file, line))
		{
			if (line.find(marker) != std::string::npos)
			{
				last = line;
			}
		}
		std::vector<std::pair<std::string, double>> values;
		const std::size_t payload = last.find(marker);
		if (payload == std::string::npos)
		{
			return values;
		}
		std::stringstream stream{ last.substr(payload + marker.size()) };
		std::string item;
		while (std::getline(stream, item, ';'))
		{
			const std::size_t eq = item.rfind('=');
			if (eq != std::string::npos)
			{
				values.emplace_back(item.substr(0, eq), std::atof(item.substr(eq + 1).c_str()));
			}
		}
		return values;
	}

	inline void Diagnostics::AppendHistory(const std::string& path, const std::vector<BenchmarkResult>& results)
	{
		std::ofstream file{ path, std::ios::app };
		if (!file)
		{
			return;
		}
		file << Detail::NowText() << "|" << BuildName() << "|";
		for (const BenchmarkResult& result : results)
		{
			file << result.name << "=" << Detail::FormatDouble(result.OperationsPerSecond(), "%.0f") << ";";
		}
		file << "\n";
	}

	inline std::string Diagnostics::BuildReport()
	{
		using Detail::DiagnosticsTextId;
		const State& state = GetState();
		const DiagnosticsLanguage language = state.options.language;
		const auto T = [language](DiagnosticsTextId id) { return std::string{ Detail::DiagnosticsText(language, id) }; };
		const Detail::DiagnosticsState& data = Detail::DiagnosticsData();
		std::ostringstream out;
		const std::string rule(72, '=');
		const std::string thin(72, '-');

		out << rule << "\n " << T(DiagnosticsTextId::Title) << "\n" << rule << "\n";
		out << Detail::PadRight(T(DiagnosticsTextId::Generated), 14) << ": " << Detail::NowText() << "\n";
		out << Detail::PadRight(T(DiagnosticsTextId::Version), 14) << ": " << R3CPP_VERSION_STRING << " ("
			<< T(BuildName()[0] == 'D' ? DiagnosticsTextId::BuildDebug : DiagnosticsTextId::BuildRelease) << ")\n";

		if (!state.options.enabled)
		{
			out << "\n" << T(DiagnosticsTextId::Disabled) << "\n";
			return out.str();
		}

		const double sessionSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - data.startedAt).count();
		out << Detail::PadRight(T(DiagnosticsTextId::Session), 14) << ": " << Detail::FormatDouble(sessionSeconds, "%.1f") << " "
			<< T(DiagnosticsTextId::SecondsSinceStart) << "\n\n";

		// ---- [1] summary ----
		int passed = 0;
		for (const CheckResult& check : state.checks)
		{
			passed += check.passed ? 1 : 0;
		}
		const std::int64_t errors = data.unhandledExceptions + data.unobservedTaskExceptions + data.frameWorkExceptions + data.objectDisposedExceptions;
		std::int64_t alive = 0;
		for (const auto& category : data.categories)
		{
			alive += category.liveCount;
		}

		out << T(DiagnosticsTextId::Summary) << "\n" << thin << "\n";
		out << "  " << Detail::PadRight(T(DiagnosticsTextId::SelfCheck), 14) << ": ";
		if (state.checks.empty())
		{
			out << T(DiagnosticsTextId::NotRun) << "\n";
		}
		else
		{
			out << (passed == static_cast<int>(state.checks.size()) ? T(DiagnosticsTextId::Pass) : T(DiagnosticsTextId::Fail)) << " " << passed << " / " << state.checks.size() << "\n";
		}
		out << "  " << Detail::PadRight(T(DiagnosticsTextId::Benchmark), 14) << ": ";
		if (state.benchmarks.empty())
		{
			out << T(DiagnosticsTextId::NotRun) << "\n";
		}
		else
		{
			out << state.benchmarks.size() << " (" << T(BuildName()[0] == 'D' ? DiagnosticsTextId::BenchmarkNoteDebug : DiagnosticsTextId::BenchmarkNoteRelease) << ")\n";
		}
		out << "  " << Detail::PadRight(T(DiagnosticsTextId::Safety), 14) << ": " << (errors == 0 ? T(DiagnosticsTextId::SafetyOk) : T(DiagnosticsTextId::SafetyWarn)) << "\n";
		out << "  " << Detail::PadRight(T(DiagnosticsTextId::Memory), 14) << ": " << Detail::FormatBytes(data.liveBytes) << " / " << Detail::FormatBytes(data.peakBytes)
			<< " (" << T(DiagnosticsTextId::AliveNowPeak) << ")\n";
		out << "  " << Detail::PadRight(T(DiagnosticsTextId::LeakCheck), 14) << ": ";
		if (alive == 0)
		{
			out << T(DiagnosticsTextId::LeakNone) << "\n\n";
		}
		else
		{
			out << Detail::FormatCount(alive) << " " << T(DiagnosticsTextId::LeakSome) << "\n\n";
		}

		// ---- [2] memory ----
		out << T(DiagnosticsTextId::MemorySection) << "\n" << thin << "\n";
		out << "  " << Detail::PadRight(T(DiagnosticsTextId::ColCategory), 16) << Detail::PadLeft(T(DiagnosticsTextId::ColAlive), 9) << Detail::PadLeft(T(DiagnosticsTextId::ColPeak), 9)
			<< Detail::PadLeft(T(DiagnosticsTextId::ColCreated), 12) << Detail::PadLeft(T(DiagnosticsTextId::ColBytesNow), 13) << Detail::PadLeft(T(DiagnosticsTextId::ColBytesPeak), 13) << "\n";
		static const DiagnosticsTextId categoryNames[] = {
			DiagnosticsTextId::CatObservers, DiagnosticsTextId::CatObservables, DiagnosticsTextId::CatSubscriptions,
			DiagnosticsTextId::CatFrameWork, DiagnosticsTextId::CatTimers, DiagnosticsTextId::CatTasks, DiagnosticsTextId::CatOther,
		};
		std::int64_t createdTotal = 0;
		for (int i = 0; i < static_cast<int>(Detail::DiagnosticsCategory::Count); ++i)
		{
			const Detail::CategoryStats& c = data.categories[i];
			createdTotal += c.createdCount;
			out << "  " << Detail::PadRight(T(categoryNames[i]), 16) << Detail::PadLeft(Detail::FormatCount(c.liveCount), 9) << Detail::PadLeft(Detail::FormatCount(c.peakCount), 9)
				<< Detail::PadLeft(Detail::FormatCount(c.createdCount), 12) << Detail::PadLeft(Detail::FormatBytes(c.liveBytes), 13) << Detail::PadLeft(Detail::FormatBytes(c.peakBytes), 13) << "\n";
		}
		out << "  " << Detail::PadRight(T(DiagnosticsTextId::Total), 16) << Detail::PadLeft(Detail::FormatCount(alive), 9) << Detail::PadLeft("", 9)
			<< Detail::PadLeft(Detail::FormatCount(createdTotal), 12) << Detail::PadLeft(Detail::FormatBytes(data.liveBytes), 13) << Detail::PadLeft(Detail::FormatBytes(data.peakBytes), 13) << "\n";
		out << "  * " << T(DiagnosticsTextId::MemoryNote) << "\n\n";

		// ---- [3] speed ----
		out << T(DiagnosticsTextId::SpeedSection) << "\n" << thin << "\n";
		const auto& frames = data.frames;
		const double frameAverage = frames.samples ? frames.totalMilliseconds / frames.samples : 0;
		out << "  " << Detail::PadRight(T(DiagnosticsTextId::Frames), 22) << ": " << Detail::FormatCount(frames.samples) << "   (" << T(DiagnosticsTextId::AverageMax) << " "
			<< Detail::FormatDouble(frameAverage) << " ms / " << Detail::FormatDouble(frames.maxMilliseconds) << " ms, " << T(DiagnosticsTextId::AtFrame) << " #"
			<< frames.maxAtSample << ")\n";
		out << "  " << Detail::PadRight(T(DiagnosticsTextId::FrameWorkPerFrame), 22) << ": " << T(DiagnosticsTextId::AverageMax) << " "
			<< Detail::FormatDouble(frames.samples ? static_cast<double>(frames.itemsTotal) / frames.samples : 0, "%.1f") << " / " << Detail::FormatCount(frames.itemsMax) << "\n";
		const auto& time = data.timeAdvances;
		out << "  " << Detail::PadRight(T(DiagnosticsTextId::TimeAdvances), 22) << ": " << Detail::FormatCount(time.samples) << "   (" << T(DiagnosticsTextId::AverageMax) << " "
			<< Detail::FormatDouble(time.samples ? time.totalMilliseconds / time.samples : 0) << " ms / " << Detail::FormatDouble(time.maxMilliseconds) << " ms)\n";
		out << "  " << Detail::PadRight(T(DiagnosticsTextId::TimersFired), 22) << ": " << Detail::FormatCount(time.itemsTotal) << "\n";
		out << "  " << Detail::PadRight(T(DiagnosticsTextId::OnNextCalls), 22) << ": " << Detail::FormatCount(data.onNextCount);
		if (frames.samples)
		{
			out << "   (" << Detail::FormatDouble(static_cast<double>(data.onNextCount) / frames.samples, "%.1f") << " " << T(DiagnosticsTextId::PerFrame) << ")";
		}
		out << "\n";
		out << "  " << Detail::PadRight(T(DiagnosticsTextId::SubscribeCalls), 22) << ": " << Detail::FormatCount(data.subscribeCount) << "\n\n";

		// ---- [4] safety ----
		out << T(DiagnosticsTextId::SafetySection) << "\n" << thin << "\n";
		out << "  " << Detail::PadRight(T(DiagnosticsTextId::Unhandled), 30) << ": " << Detail::FormatCount(data.unhandledExceptions) << "\n";
		out << "  " << Detail::PadRight(T(DiagnosticsTextId::Unobserved), 30) << ": " << Detail::FormatCount(data.unobservedTaskExceptions) << "\n";
		out << "  " << Detail::PadRight(T(DiagnosticsTextId::FrameWorkThrew), 30) << ": " << Detail::FormatCount(data.frameWorkExceptions) << "\n";
		out << "  " << Detail::PadRight(T(DiagnosticsTextId::DisposedUsed), 30) << ": " << Detail::FormatCount(data.objectDisposedExceptions) << "\n";
		out << "  " << T(DiagnosticsTextId::RecentErrors) << ":\n";
		if (data.recentErrors.empty())
		{
			out << "    " << T(DiagnosticsTextId::None) << "\n";
		}
		for (const std::string& error : data.recentErrors)
		{
			out << "    - " << error << "\n";
		}
		out << "\n";

		// ---- [5] self-check ----
		out << T(DiagnosticsTextId::SelfCheckSection) << "\n" << thin << "\n";
		if (state.checks.empty())
		{
			out << "  " << T(DiagnosticsTextId::NotRun) << "\n";
		}
		for (const CheckResult& check : state.checks)
		{
			out << "  " << Detail::PadRight(check.passed ? T(DiagnosticsTextId::Pass) : T(DiagnosticsTextId::Fail), 6) << check.name;
			if (!check.passed)
			{
				out << "  -> " << check.message;
			}
			out << "\n";
		}
		out << "\n";

		// ---- [6] benchmark ----
		out << T(DiagnosticsTextId::BenchmarkSection) << "\n" << thin << "\n";
		if (state.benchmarks.empty())
		{
			out << "  " << T(DiagnosticsTextId::NotRun) << "\n";
		}
		else
		{
			out << "  " << Detail::PadRight(T(DiagnosticsTextId::ColCase), 40) << Detail::PadLeft(T(DiagnosticsTextId::ColTime), 11) << Detail::PadLeft(T(DiagnosticsTextId::ColThroughput), 13)
				<< Detail::PadLeft(T(DiagnosticsTextId::ColPeakMemory), 12) << "   " << T(DiagnosticsTextId::ColVsLast) << "\n";
			for (const BenchmarkResult& result : state.benchmarks)
			{
				std::string versus = T(DiagnosticsTextId::FirstRun);
				for (const auto& [name, previous] : state.previousBenchmarks)
				{
					if (name == result.name && previous > 0)
					{
						const double change = (result.OperationsPerSecond() / previous - 1.0) * 100.0;
						versus = (change >= 0 ? "+" : "") + Detail::FormatDouble(change, "%.1f") + "%";
					}
				}
				out << "  " << Detail::PadRight(result.name, 40) << Detail::PadLeft(Detail::FormatDouble(result.milliseconds, "%.2f") + " ms", 11)
					<< Detail::PadLeft(Detail::FormatRate(result.OperationsPerSecond()), 13) << Detail::PadLeft(Detail::FormatBytes(result.peakBytes), 12) << "   " << versus << "\n";
			}
		}
		out << rule << "\n";
		return out.str();
	}
}
