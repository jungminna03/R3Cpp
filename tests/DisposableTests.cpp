#include "TestCommon.hpp"

using namespace R3;

TEST_CASE("Disposable::Create runs once")
{
	int count = 0;
	Disposable d = Disposable::Create([&] { ++count; });
	d.Dispose();
	d.Dispose();
	CHECK(count == 1);
}

TEST_CASE("Disposable::Empty and Combine")
{
	int count = 0;
	Disposable::Empty.Dispose();
	Disposable combined = Disposable::Combine({ Disposable::Create([&] { ++count; }), Disposable::Create([&] { ++count; }) });
	combined.Dispose();
	CHECK(count == 2);
}

TEST_CASE("CompositeDisposable: Clear keeps it usable, Dispose disposes later additions immediately")
{
	int count = 0;
	CompositeDisposable composite;
	composite.Add(Disposable::Create([&] { ++count; }));
	composite.Clear();
	CHECK(count == 1);
	CHECK(composite.Count() == 0);

	composite.Add(Disposable::Create([&] { ++count; }));
	composite.Dispose();
	CHECK(count == 2);

	composite.Add(Disposable::Create([&] { ++count; }));
	CHECK(count == 3);
}

TEST_CASE("CompositeDisposable::Remove disposes the item")
{
	int count = 0;
	CompositeDisposable composite;
	Disposable d = Disposable::Create([&] { ++count; });
	composite.Add(d);
	CHECK(composite.Contains(d));
	CHECK(composite.Remove(d));
	CHECK(count == 1);
	CHECK_FALSE(composite.Remove(d));
}

TEST_CASE("DisposableBag disposes on destruction (RAII)")
{
	int count = 0;
	{
		DisposableBag bag;
		Disposable::Create([&] { ++count; }).AddTo(bag);
		Disposable::Create([&] { ++count; }).AddTo(bag);
	}
	CHECK(count == 2);
}

TEST_CASE("SerialDisposable replaces and disposes previous")
{
	int first = 0;
	int second = 0;
	auto serial = std::make_shared<SerialDisposable>();
	serial->Disposable(Disposable::Create([&] { ++first; }));
	serial->Disposable(Disposable::Create([&] { ++second; }));
	CHECK(first == 1);
	serial->Dispose();
	CHECK(second == 1);
}

TEST_CASE("SingleAssignmentDisposable: assign after dispose disposes immediately, double assign throws")
{
	int count = 0;
	SingleAssignmentDisposable single;
	single.Disposable(Disposable::Create([] {}));
	CHECK_THROWS_AS(single.Disposable(Disposable::Create([] {})), InvalidOperationException);

	SingleAssignmentDisposable disposedFirst;
	disposedFirst.Dispose();
	disposedFirst.Disposable(Disposable::Create([&] { ++count; }));
	CHECK(count == 1);
}
