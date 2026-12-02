#include "TestCommon.hpp"

using namespace R3;

TEST_CASE("Return / Empty / Never / Throw")
{
	std::vector<int> values;
	int completed = 0;
	Observable<>::Return(7).Subscribe([&](int x) { values.push_back(x); }, [&] { ++completed; });
	CHECK(values == std::vector<int>{ 7 });
	CHECK(completed == 1);

	Observable<>::Empty<int>().Subscribe([](int) {}, [&] { ++completed; });
	CHECK(completed == 2);

	Observable<>::Never<int>().Subscribe([](int) {}, [&] { ++completed; });
	CHECK(completed == 2);

	bool failed = false;
	Observable<>::Throw<int>(std::make_exception_ptr(std::runtime_error{ "x" })).Subscribe([](int) {}, [&](Result r) { failed = r.IsFailure(); });
	CHECK(failed);
}

TEST_CASE("Failure without an error handler goes to the unhandled handler")
{
	UnhandledCapture capture;
	Observable<>::Throw<int>(std::make_exception_ptr(std::runtime_error{ "lost" })).Subscribe([](int) {});
	REQUIRE(capture.messages.size() == 1);
	CHECK(capture.messages[0] == "lost");
}

TEST_CASE("Create")
{
	int disposed = 0;
	auto source = Observable<>::Create<int>([&](std::shared_ptr<Observer<int>> observer) {
		observer->OnNext(1);
		observer->OnNext(2);
		return Disposable::Create([&] { ++disposed; });
	});
	std::vector<int> values;
	Disposable d = source.Subscribe([&](int x) { values.push_back(x); });
	d.Dispose();
	CHECK(values == std::vector<int>{ 1, 2 });
	CHECK(disposed == 1);
}

TEST_CASE("Defer creates the source per subscription")
{
	int created = 0;
	auto source = Observable<>::Defer([&] {
		++created;
		return Observable<>::Return(created);
	});
	std::vector<int> values;
	source.Subscribe([&](int x) { values.push_back(x); });
	source.Subscribe([&](int x) { values.push_back(x); });
	CHECK(values == std::vector<int>{ 1, 2 });
}

TEST_CASE("Unconfigured providers throw NotSupportedException")
{
	CHECK_THROWS_AS(Observable<>::EveryUpdate().Subscribe(), NotSupportedException);
}
