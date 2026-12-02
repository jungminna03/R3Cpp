#include "TestCommon.hpp"

using namespace R3;

TEST_CASE("FirstAsync completes with the first (matching) value and unsubscribes")
{
	Subject<int> subject;
	auto first = subject.FirstAsync();
	auto even = subject.FirstAsync([](int x) { return x % 2 == 0; });
	subject.OnNext(1);
	REQUIRE(first.IsCompleted());
	CHECK(first.GetResult() == 1);
	CHECK_FALSE(even.IsCompleted());
	subject.OnNext(2);
	CHECK(even.GetResult() == 2);
	CHECK(subject.ObserverCount() == 0);
}

TEST_CASE("FirstAsync: empty sequence fails, OrDefault returns the default")
{
	auto first = Observable<>::Empty<int>().FirstAsync();
	CHECK(first.Status() == UniTaskStatus::Faulted);
	CHECK_THROWS_AS(first.GetResult(), InvalidOperationException);
	CHECK(Observable<>::Empty<int>().FirstOrDefaultAsync(9).GetResult() == 9);
}

TEST_CASE("FirstAsync: cancellation disposes the subscription")
{
	Subject<int> subject;
	CancellationTokenSource cts;
	auto first = subject.FirstAsync(cts.Token());
	CHECK(subject.ObserverCount() == 1);
	cts.Cancel();
	CHECK(first.Status() == UniTaskStatus::Canceled);
	CHECK(subject.ObserverCount() == 0);
}

TEST_CASE("LastAsync / WaitAsync / ToArrayAsync")
{
	CHECK(Observable<>::Range(1, 3).LastAsync().GetResult() == 3);
	CHECK(Observable<>::Range(1, 3).ToArrayAsync().GetResult() == std::vector<int>{ 1, 2, 3 });
	auto wait = Observable<>::Range(1, 3).WaitAsync();
	CHECK(wait.Status() == UniTaskStatus::Succeeded);
}

TEST_CASE("The exe-framework pattern: first of several inputs, as a value")
{
	enum class Next
	{
		Ingame,
		Quit,
	};
	Subject<Unit> submit;
	Subject<Unit> cancel;
	auto next = Observable<>::Merge(
		submit.Select([](Unit) { return Next::Ingame; }),
		cancel.Select([](Unit) { return Next::Quit; })).FirstAsync();
	cancel.OnNext(Unit::Default);
	submit.OnNext(Unit::Default);
	REQUIRE(next.IsCompleted());
	CHECK(next.GetResult() == Next::Quit);
	CHECK(submit.ObserverCount() == 0);
	CHECK(cancel.ObserverCount() == 0);
}

TEST_CASE("co_await an observable's FirstAsync inside a coroutine")
{
	ProviderScope providers;
	Subject<int> clicks;
	std::vector<int> log;
	auto flow = [&]() -> UniTask<> {
		log.push_back(co_await clicks.FirstAsync());
		co_await UniTask<>::Yield();
		log.push_back(co_await clicks.FirstAsync());
	}();
	clicks.OnNext(1);
	clicks.OnNext(2); // during Yield: nobody listens
	providers.frame->Advance();
	clicks.OnNext(3);
	CHECK(flow.IsCompleted());
	CHECK(log == std::vector<int>{ 1, 3 });
}
