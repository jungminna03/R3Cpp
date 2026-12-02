#include "TestCommon.hpp"

using namespace R3;

TEST_CASE("CancellationToken: None never cancels")
{
	CancellationToken none;
	CHECK_FALSE(none.CanBeCanceled());
	CHECK_FALSE(none.IsCancellationRequested());
	CHECK_NOTHROW(none.ThrowIfCancellationRequested());
}

TEST_CASE("CancellationTokenSource: callbacks run LIFO, once")
{
	CancellationTokenSource cts;
	std::vector<int> order;
	cts.Token().Register([&] { order.push_back(1); });
	cts.Token().Register([&] { order.push_back(2); });
	cts.Cancel();
	cts.Cancel();
	CHECK(order == std::vector<int>{ 2, 1 });
	CHECK(cts.Token().IsCancellationRequested());
	CHECK_THROWS_AS(cts.Token().ThrowIfCancellationRequested(), OperationCanceledException);
}

TEST_CASE("CancellationToken::Register after cancel runs immediately; disposing a registration unregisters")
{
	CancellationTokenSource cts;
	int count = 0;
	auto registration = cts.Token().Register([&] { ++count; });
	registration.Dispose();
	cts.Cancel();
	CHECK(count == 0);

	cts.Token().Register([&] { ++count; });
	CHECK(count == 1);
}

TEST_CASE("CreateLinkedTokenSource follows its parents")
{
	CancellationTokenSource a;
	CancellationTokenSource b;
	auto linked = CancellationTokenSource::CreateLinkedTokenSource(a.Token(), b.Token());
	CHECK_FALSE(linked.IsCancellationRequested());
	b.Cancel();
	CHECK(linked.IsCancellationRequested());
	CHECK_FALSE(a.IsCancellationRequested());
}

TEST_CASE("Disposable::AddTo(CancellationToken) disposes on cancel")
{
	CancellationTokenSource cts;
	int count = 0;
	Disposable::Create([&] { ++count; }).AddTo(cts.Token());
	cts.Cancel();
	CHECK(count == 1);
}

TEST_CASE("CancellationDisposable cancels on dispose")
{
	auto disposable = std::make_shared<CancellationDisposable>();
	CancellationToken token = disposable->Token();
	DisposableBag bag;
	Disposable{ disposable }.AddTo(bag);
	bag.Dispose();
	CHECK(token.IsCancellationRequested());
}
