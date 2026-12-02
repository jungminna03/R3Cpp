#include "TestCommon.hpp"

using namespace R3;

TEST_CASE("ReactiveProperty sends the current value, then changes; equal values are skipped")
{
	ReactiveProperty<int> hp{ 100 };
	std::vector<int> values;
	hp.Subscribe([&](int x) { values.push_back(x); });
	hp.Value(80);
	hp.Value(80);
	hp.OnNext(80); // OnNext always notifies
	hp.ForceNotify();
	CHECK(values == std::vector<int>{ 100, 80, 80, 80 });
	CHECK(hp.Value() == 80);
}

TEST_CASE("ReadOnlyReactiveProperty view")
{
	ReactiveProperty<std::string> name{ "a" };
	ReadOnlyReactiveProperty<std::string> readOnly = name.ToReadOnlyReactiveProperty();
	name.Value("b");
	CHECK(readOnly.CurrentValue() == "b");
}

TEST_CASE("Observable::ToReadOnlyReactiveProperty follows the source and stops when dropped")
{
	Subject<int> source;
	{
		auto property = source.ToReadOnlyReactiveProperty(0);
		CHECK(property.CurrentValue() == 0);
		source.OnNext(5);
		CHECK(property.CurrentValue() == 5);
		std::vector<int> values;
		property.Select([](int x) { return x * 2; }).Subscribe([&](int x) { values.push_back(x); });
		source.OnNext(6);
		CHECK(values == std::vector<int>{ 10, 12 });
	}
	CHECK(source.ObserverCount() == 0);
}

TEST_CASE("ReactiveProperty completion")
{
	ReactiveProperty<int> property{ 1 };
	int completed = 0;
	property.Subscribe([](int) {}, [&] { ++completed; });
	property.OnCompleted();
	property.Value(2); // ignored after completion
	CHECK(completed == 1);
	CHECK(property.Value() == 1);
}
