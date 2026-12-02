#include "TestCommon.hpp"

using namespace R3;

TEST_CASE("Subject: OnNext reaches every subscriber; disposing stops it")
{
	Subject<int> subject;
	std::vector<int> a;
	std::vector<int> b;
	Disposable da = subject.Subscribe([&](int x) { a.push_back(x); });
	subject.Subscribe([&](int x) { b.push_back(x); });
	subject.OnNext(1);
	da.Dispose();
	subject.OnNext(2);
	CHECK(a == std::vector<int>{ 1 });
	CHECK(b == std::vector<int>{ 1, 2 });
	CHECK(subject.ObserverCount() == 1);
}

TEST_CASE("Subject: OnCompleted reaches subscribers and late subscribers")
{
	Subject<int> subject;
	int completed = 0;
	subject.Subscribe([](int) {}, [&](Result r) { CHECK(r.IsSuccess()); ++completed; });
	subject.OnCompleted();
	subject.OnNext(1); // ignored
	subject.Subscribe([](int) {}, [&] { ++completed; });
	CHECK(completed == 2);
}

TEST_CASE("Subject: subscribers added while publishing do not get the current value")
{
	Subject<int> subject;
	std::vector<int> late;
	DisposableBag bag;
	bool added = false;
	subject.Subscribe([&](int) {
		if (!added)
		{
			added = true;
			subject.Subscribe([&](int x) { late.push_back(x); }).AddTo(bag);
		}
	}).AddTo(bag);
	subject.OnNext(1);
	subject.OnNext(2);
	CHECK(late == std::vector<int>{ 2 });
}

TEST_CASE("Subject: a subscriber may dispose itself during OnNext")
{
	Subject<int> subject;
	std::vector<int> values;
	Disposable self;
	self = subject.Subscribe([&](int x) {
		values.push_back(x);
		self.Dispose();
	});
	subject.OnNext(1);
	subject.OnNext(2);
	CHECK(values == std::vector<int>{ 1 });
}

TEST_CASE("Subject: exceptions in OnNext go to OnErrorResume and the stream continues")
{
	UnhandledCapture capture;
	Subject<int> subject;
	std::vector<int> values;
	subject.Subscribe([&](int x) {
		if (x == 2)
		{
			throw std::runtime_error{ "boom" };
		}
		values.push_back(x);
	});
	subject.OnNext(1);
	subject.OnNext(2);
	subject.OnNext(3);
	CHECK(values == std::vector<int>{ 1, 3 });
	REQUIRE(capture.messages.size() == 1);
	CHECK(capture.messages[0] == "boom");
}

TEST_CASE("Subject: Dispose completes observers and rejects further use")
{
	Subject<int> subject;
	int completed = 0;
	subject.Subscribe([](int) {}, [&] { ++completed; });
	subject.Dispose();
	CHECK(completed == 1);
	CHECK(subject.IsDisposed());
	CHECK_THROWS_AS(subject.OnNext(1), ObjectDisposedException);
}

TEST_CASE("Subject: destroying the last handle disposes observers silently")
{
	int completed = 0;
	std::weak_ptr<IDisposable> observer;
	{
		Subject<int> subject;
		Disposable d = subject.Subscribe([](int) {}, [&] { ++completed; });
		observer = d.Get();
	}
	CHECK(completed == 0);
	CHECK(observer.expired());
}

TEST_CASE("BehaviorSubject sends the latest value on subscribe")
{
	BehaviorSubject<int> subject{ 1 };
	subject.OnNext(2);
	std::vector<int> values;
	subject.Subscribe([&](int x) { values.push_back(x); });
	subject.OnNext(3);
	CHECK(values == std::vector<int>{ 2, 3 });
	CHECK(subject.Value() == 3);
}

TEST_CASE("Subject<Unit> accepts nullary callbacks")
{
	Subject<Unit> subject;
	int count = 0;
	subject.Subscribe([&] { ++count; });
	subject.OnNext(Unit::Default);
	CHECK(count == 1);
}
