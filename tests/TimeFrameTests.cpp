#include "TestCommon.hpp"

using namespace R3;
using namespace std::chrono_literals;

TEST_CASE("EveryUpdate emits once per frame, disposing stops it")
{
	ProviderScope providers;
	int count = 0;
	Disposable d = Observable<>::EveryUpdate().Subscribe([&] { ++count; });
	providers.frame->Advance(3);
	CHECK(count == 3);
	d.Dispose();
	providers.frame->Advance(2);
	CHECK(count == 3);
	CHECK(providers.frame->GetRegisteredCount() == 0);
}

TEST_CASE("EveryUpdate(CancellationToken) completes on cancel")
{
	ProviderScope providers;
	CancellationTokenSource cts;
	int count = 0;
	int completed = 0;
	Observable<>::EveryUpdate(cts.Token()).Subscribe([&] { ++count; }, [&] { ++completed; });
	providers.frame->Advance();
	cts.Cancel();
	providers.frame->Advance();
	CHECK(count == 1);
	CHECK(completed == 1);
}

TEST_CASE("TimerFrame / IntervalFrame")
{
	ProviderScope providers;
	int timer = 0;
	int completed = 0;
	Observable<>::TimerFrame(3).Subscribe([&] { ++timer; }, [&] { ++completed; });
	providers.frame->Advance(2);
	CHECK(timer == 0);
	providers.frame->Advance();
	CHECK(timer == 1);
	CHECK(completed == 1);

	int interval = 0;
	Disposable d = Observable<>::IntervalFrame(2).Subscribe([&] { ++interval; });
	providers.frame->Advance(6);
	CHECK(interval == 3);
	d.Dispose();
}

TEST_CASE("Timer / Interval on ManualTimeProvider")
{
	ProviderScope providers;
	int timer = 0;
	int completed = 0;
	Observable<>::Timer(1s).Subscribe([&] { ++timer; }, [&] { ++completed; });
	providers.time->Advance(0.5s);
	CHECK(timer == 0);
	providers.time->Advance(0.5s);
	CHECK(timer == 1);
	CHECK(completed == 1);

	int interval = 0;
	Disposable d = Observable<>::Interval(100ms).Subscribe([&] { ++interval; });
	providers.time->Advance(350ms);
	CHECK(interval == 3);
	d.Dispose();
	providers.time->Advance(1s);
	CHECK(interval == 3);
}

TEST_CASE("ThrottleFirst / ThrottleFirstFrame")
{
	ProviderScope providers;
	Subject<int> subject;
	std::vector<int> byTime;
	std::vector<int> byFrame;
	subject.ThrottleFirst(1s).Subscribe([&](int x) { byTime.push_back(x); });
	subject.ThrottleFirstFrame(2).Subscribe([&](int x) { byFrame.push_back(x); });

	subject.OnNext(1);
	subject.OnNext(2);
	providers.time->Advance(0.5s);
	providers.frame->Advance();
	subject.OnNext(3);
	providers.time->Advance(0.5s);
	providers.frame->Advance();
	subject.OnNext(4);
	CHECK(byTime == std::vector<int>{ 1, 4 });
	CHECK(byFrame == std::vector<int>{ 1, 4 });
}

TEST_CASE("Debounce / DebounceFrame")
{
	ProviderScope providers;
	Subject<int> subject;
	std::vector<int> byTime;
	std::vector<int> byFrame;
	subject.Debounce(1s).Subscribe([&](int x) { byTime.push_back(x); });
	subject.DebounceFrame(2).Subscribe([&](int x) { byFrame.push_back(x); });

	subject.OnNext(1);
	providers.time->Advance(0.5s);
	providers.frame->Advance();
	subject.OnNext(2);
	providers.time->Advance(0.5s);
	providers.frame->Advance();
	CHECK(byTime.empty());
	CHECK(byFrame.empty());
	providers.time->Advance(0.5s);
	providers.frame->Advance();
	CHECK(byTime == std::vector<int>{ 2 });
	CHECK(byFrame == std::vector<int>{ 2 });
}

TEST_CASE("DelayFrame delays values and completion")
{
	ProviderScope providers;
	Subject<int> subject;
	std::vector<int> values;
	int completed = 0;
	subject.DelayFrame(2).Subscribe([&](int x) { values.push_back(x); }, [&] { ++completed; });
	subject.OnNext(1);
	subject.OnCompleted();
	providers.frame->Advance();
	CHECK(values.empty());
	providers.frame->Advance();
	CHECK(values == std::vector<int>{ 1 });
	CHECK(completed == 1);
}

TEST_CASE("Frame work that throws is removed and reported")
{
	ProviderScope providers;
	UnhandledCapture capture;
	class Throwing final : public IFrameRunnerWorkItem
	{
	public:
		bool MoveNext(std::int64_t) override { throw std::runtime_error{ "frame" }; }
	};
	providers.frame->Register(std::make_shared<Throwing>());
	providers.frame->Advance();
	CHECK(providers.frame->GetRegisteredCount() == 0);
	REQUIRE(capture.messages.size() == 1);
	CHECK(capture.messages[0] == "frame");
}
