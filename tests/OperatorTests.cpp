#include "TestCommon.hpp"

using namespace R3;

namespace
{
	template <class T>
	std::vector<T> Collect(const Observable<T>& source)
	{
		std::vector<T> values;
		source.Subscribe([&](const T& x) { values.push_back(x); });
		return values;
	}
}

TEST_CASE("Where / Select / Do")
{
	std::vector<int> seen;
	auto values = Collect(Observable<>::Range(1, 6)
		.Where([](int x) { return x % 2 == 0; })
		.Do([&](int x) { seen.push_back(x); })
		.Select([](int x) { return std::to_string(x * 10); }));
	CHECK(values == std::vector<std::string>{ "20", "40", "60" });
	CHECK(seen == std::vector<int>{ 2, 4, 6 });
}

TEST_CASE("Take / Skip / TakeWhile / SkipWhile")
{
	CHECK(Collect(Observable<>::Range(1, 10).Take(3)) == std::vector<int>{ 1, 2, 3 });
	CHECK(Collect(Observable<>::Range(1, 5).Skip(3)) == std::vector<int>{ 4, 5 });
	CHECK(Collect(Observable<>::Range(1, 5).TakeWhile([](int x) { return x < 3; })) == std::vector<int>{ 1, 2 });
	CHECK(Collect(Observable<>::Range(1, 5).SkipWhile([](int x) { return x < 3; })) == std::vector<int>{ 3, 4, 5 });
	CHECK(Collect(Observable<>::Range(1, 5).Take(0)).empty());
}

TEST_CASE("Take completes and unsubscribes from a hot source")
{
	Subject<int> subject;
	std::vector<int> values;
	int completed = 0;
	subject.Take(2).Subscribe([&](int x) { values.push_back(x); }, [&] { ++completed; });
	subject.OnNext(1);
	subject.OnNext(2);
	subject.OnNext(3);
	CHECK(values == std::vector<int>{ 1, 2 });
	CHECK(completed == 1);
	CHECK(subject.ObserverCount() == 0);
}

TEST_CASE("DistinctUntilChanged / Scan / Pairwise / Prepend")
{
	Subject<int> subject;
	auto sum = std::vector<int>{};
	subject.Scan([](int acc, int x) { return acc + x; }).Subscribe([&](int x) { sum.push_back(x); });
	std::vector<std::pair<int, int>> pairs;
	subject.Pairwise().Subscribe([&](const PairwiseValue<int>& p) { pairs.push_back({ p.Previous, p.Current }); });

	std::vector<int> distinctValues;
	subject.DistinctUntilChanged().Subscribe([&](int x) { distinctValues.push_back(x); });
	for (int x : { 1, 1, 2, 2, 3 })
	{
		subject.OnNext(x);
	}
	CHECK(distinctValues == std::vector<int>{ 1, 2, 3 });
	CHECK(sum == std::vector<int>{ 1, 2, 4, 6, 9 });
	CHECK(pairs == std::vector<std::pair<int, int>>{ { 1, 1 }, { 1, 2 }, { 2, 2 }, { 2, 3 } });
	CHECK(Collect(Observable<>::Range(1, 2).Prepend(0)) == std::vector<int>{ 0, 1, 2 });

	std::vector<std::string> seeded;
	Observable<>::Range(1, 3).Scan(std::string{ ">" }, [](const std::string& acc, int x) { return acc + std::to_string(x); })
		.Subscribe([&](const std::string& s) { seeded.push_back(s); });
	CHECK(seeded == std::vector<std::string>{ ">1", ">12", ">123" });
}

TEST_CASE("TakeUntil(other) completes when other emits")
{
	Subject<int> source;
	Subject<Unit> stop;
	std::vector<int> values;
	int completed = 0;
	source.TakeUntil(stop).Subscribe([&](int x) { values.push_back(x); }, [&] { ++completed; });
	source.OnNext(1);
	stop.OnNext(Unit::Default);
	source.OnNext(2);
	CHECK(values == std::vector<int>{ 1 });
	CHECK(completed == 1);
	CHECK(source.ObserverCount() == 0);
	CHECK(stop.ObserverCount() == 0);
}

TEST_CASE("TakeUntil(CancellationToken) completes on cancel")
{
	CancellationTokenSource cts;
	Subject<int> source;
	std::vector<int> values;
	int completed = 0;
	source.TakeUntil(cts.Token()).Subscribe([&](int x) { values.push_back(x); }, [&] { ++completed; });
	source.OnNext(1);
	cts.Cancel();
	source.OnNext(2);
	CHECK(values == std::vector<int>{ 1 });
	CHECK(completed == 1);
	CHECK(source.ObserverCount() == 0);
}

TEST_CASE("Merge: values from all, completes after all")
{
	Subject<int> a;
	Subject<int> b;
	std::vector<int> values;
	int completed = 0;
	Observable<>::Merge(a.AsObservable(), b.AsObservable()).Subscribe([&](int x) { values.push_back(x); }, [&] { ++completed; });
	a.OnNext(1);
	b.OnNext(2);
	a.OnCompleted();
	CHECK(completed == 0);
	b.OnNext(3);
	b.OnCompleted();
	CHECK(values == std::vector<int>{ 1, 2, 3 });
	CHECK(completed == 1);

	Subject<int> c;
	Subject<int> d;
	std::vector<int> merged;
	c.Merge(d).Subscribe([&](int x) { merged.push_back(x); });
	d.OnNext(4);
	c.OnNext(5);
	CHECK(merged == std::vector<int>{ 4, 5 });
}

TEST_CASE("Disposing the subscription detaches the whole chain")
{
	Subject<int> subject;
	Disposable d = subject.Where([](int) { return true; }).Select([](int x) { return x; }).Subscribe();
	CHECK(subject.ObserverCount() == 1);
	d.Dispose();
	CHECK(subject.ObserverCount() == 0);
}

TEST_CASE("A chain does not leak after dispose")
{
	std::weak_ptr<IDisposable> weak;
	{
		Subject<int> subject;
		Disposable d = subject.Where([](int) { return true; }).Select([](int x) { return x * 2; }).Subscribe();
		weak = d.Get();
		d.Dispose();
	}
	CHECK(weak.expired());
}

TEST_CASE("AsUnitObservable")
{
	auto values = Collect(Observable<>::Range(1, 2).AsUnitObservable());
	CHECK(values.size() == 2);
}
