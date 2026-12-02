#include "TestCommon.hpp"

using namespace R3;
using namespace std::chrono_literals;

namespace
{
	UniTask<int> ReturnsSynchronously()
	{
		co_return 42;
	}

	UniTask<int> AddAfterFrames(int a, int b)
	{
		co_await UniTask<>::Yield();
		co_await UniTask<>::DelayFrame(2);
		co_return a + b;
	}

	UniTask<> Throws()
	{
		co_await UniTask<>::Yield();
		throw std::runtime_error{ "async boom" };
	}

	UniTask<std::string> Chain(std::vector<std::string>& log)
	{
		log.push_back("start");
		const int sum = co_await AddAfterFrames(1, 2);
		log.push_back("sum=" + std::to_string(sum));
		co_await UniTask<>::Delay(1s);
		log.push_back("delayed");
		co_return "done";
	}
}

TEST_CASE("UniTask: synchronous completion is hot and immediate")
{
	UniTask<int> task = ReturnsSynchronously();
	CHECK(task.IsCompleted());
	CHECK(task.GetResult() == 42);
}

TEST_CASE("UniTask: Yield / DelayFrame are driven by the frame provider")
{
	ProviderScope providers;
	UniTask<int> task = AddAfterFrames(2, 3);
	CHECK_FALSE(task.IsCompleted());
	providers.frame->Advance(); // Yield
	CHECK_FALSE(task.IsCompleted());
	providers.frame->Advance(2); // DelayFrame(2)
	REQUIRE(task.IsCompleted());
	CHECK(task.GetResult() == 5);
}

TEST_CASE("UniTask: awaiting a chain with Delay")
{
	ProviderScope providers;
	std::vector<std::string> log;
	UniTask<std::string> task = Chain(log);
	CHECK(log == std::vector<std::string>{ "start" });
	providers.frame->Advance(3);
	CHECK(log == std::vector<std::string>{ "start", "sum=3" });
	providers.time->Advance(0.5s);
	CHECK_FALSE(task.IsCompleted());
	providers.time->Advance(0.5s);
	REQUIRE(task.IsCompleted());
	CHECK(task.GetResult() == "done");
	CHECK(log.back() == "delayed");
}

TEST_CASE("UniTask: exceptions propagate to the awaiter")
{
	ProviderScope providers;
	auto outer = []() -> UniTask<std::string> {
		try
		{
			co_await Throws();
		}
		catch (const std::runtime_error& e)
		{
			co_return std::string{ "caught: " } + e.what();
		}
		co_return "not thrown";
	}();
	providers.frame->Advance();
	REQUIRE(outer.IsCompleted());
	CHECK(outer.GetResult() == "caught: async boom");
}

TEST_CASE("UniTask: cancellation through a token")
{
	ProviderScope providers;
	CancellationTokenSource cts;
	auto task = [](CancellationToken ct) -> UniTask<std::string> {
		try
		{
			co_await UniTask<>::Delay(10s, ct);
		}
		catch (const OperationCanceledException&)
		{
			co_return "canceled";
		}
		co_return "finished";
	}(cts.Token());
	CHECK_FALSE(task.IsCompleted());
	cts.Cancel();
	REQUIRE(task.IsCompleted());
	CHECK(task.GetResult() == "canceled");
	CHECK(providers.time->GetActiveTimerCount() == 0);
}

TEST_CASE("UniTask: Forget reports failures, canceled tasks are not reported")
{
	ProviderScope providers;
	UnhandledCapture capture;
	Throws().Forget();
	providers.frame->Advance();
	REQUIRE(capture.messages.size() == 1);
	CHECK(capture.messages[0] == "async boom");

	CancellationTokenSource cts;
	UniTask<>::Delay(1s, cts.Token()).Forget();
	cts.Cancel();
	CHECK(capture.messages.size() == 1);
}

TEST_CASE("UniTask: an unobserved failure is reported when its last handle goes away")
{
	UnhandledCapture capture;
	{
		auto task = UniTask<>::FromException(std::make_exception_ptr(std::runtime_error{ "unobserved" }));
	}
	REQUIRE(capture.messages.size() == 1);
	CHECK(capture.messages[0] == "unobserved");
}

TEST_CASE("UniTask: dropping the handle does not stop a running async function (C# semantics)")
{
	ProviderScope providers;
	int steps = 0;
	auto run = [&]() -> UniTask<> {
		++steps;
		co_await UniTask<>::Yield();
		++steps;
	};
	run().Forget();
	providers.frame->Advance();
	CHECK(steps == 2);
}

TEST_CASE("UniTask: WaitUntil / WaitWhile check once per frame")
{
	ProviderScope providers;
	bool ready = false;
	auto until = UniTask<>::WaitUntil([&] { return ready; });
	auto whileNot = UniTask<>::WaitWhile([&] { return !ready; });
	providers.frame->Advance();
	CHECK_FALSE(until.IsCompleted());
	ready = true;
	providers.frame->Advance();
	CHECK(until.IsCompleted());
	CHECK(whileNot.IsCompleted());
}

TEST_CASE("UniTask: WhenAll / WhenAny")
{
	ProviderScope providers;
	auto all = UniTask<>::WhenAll(UniTask<>::DelayFrame(1), UniTask<>::DelayFrame(3));
	auto values = UniTask<>::WhenAll(AddAfterFrames(1, 1), AddAfterFrames(2, 2));
	auto any = UniTask<>::WhenAny(UniTask<>::DelayFrame(4), UniTask<>::DelayFrame(2));
	auto anyValue = UniTask<>::WhenAny(std::vector<UniTask<int>>{ AddAfterFrames(5, 5), UniTask<>::FromResult(7) });

	REQUIRE(anyValue.IsCompleted());
	CHECK(anyValue.GetResult() == std::pair<int, int>{ 1, 7 });

	providers.frame->Advance(2);
	REQUIRE(any.IsCompleted());
	CHECK(any.GetResult() == 1);
	CHECK_FALSE(all.IsCompleted());
	providers.frame->Advance();
	CHECK(all.IsCompleted());
	CHECK(values.IsCompleted());
	CHECK(values.GetResult() == std::tuple<int, int>{ 2, 4 });
}

TEST_CASE("UniTaskCompletionSource")
{
	UniTaskCompletionSource<int> source;
	auto awaiting = [](UniTask<int> task) -> UniTask<int> { co_return (co_await task) * 2; }(source.Task());
	CHECK_FALSE(awaiting.IsCompleted());
	source.TrySetResult(21);
	REQUIRE(awaiting.IsCompleted());
	CHECK(awaiting.GetResult() == 42);
	CHECK_FALSE(source.TrySetResult(1));
}

TEST_CASE("UniTask: AttachExternalCancellation")
{
	UniTaskCompletionSource<> source;
	CancellationTokenSource cts;
	auto attached = source.Task().AttachExternalCancellation(cts.Token());
	cts.Cancel();
	CHECK(attached.Status() == UniTaskStatus::Canceled);
	source.TrySetResult();
}

TEST_CASE("UniTask: local destructors run before the awaiter resumes (C# using/finally order)")
{
	ProviderScope providers;
	std::vector<std::string> log;
	struct Guard
	{
		std::vector<std::string>* log;
		~Guard() { log->push_back("guard"); }
	};
	auto inner = [&]() -> UniTask<> {
		Guard guard{ &log };
		co_await UniTask<>::Yield();
		co_return;
	};
	auto outer = [&]() -> UniTask<> {
		co_await inner();
		log.push_back("resumed");
	}();
	providers.frame->Advance();
	CHECK(log == std::vector<std::string>{ "guard", "resumed" });
}
