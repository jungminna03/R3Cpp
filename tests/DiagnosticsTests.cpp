#include "TestCommon.hpp"

using namespace R3;

TEST_CASE("Diagnostics: every built-in self-check passes and the report is written")
{
	DiagnosticsOptions options;
	options.enabled = true;
	options.benchmarkScale = 0.05; // keep the test fast
	options.reportPath = "R3CppReport.test.txt";
	options.historyPath = "R3CppBenchmarkHistory.test.txt";
	options.language = DiagnosticsLanguage::Korean;
	options.writeReportOnExit = false;
	Diagnostics::Start(options);

	for (const auto& check : Diagnostics::SelfCheckResults())
	{
		INFO(check.name << " -> " << check.message);
		CHECK(check.passed);
	}
	CHECK(Diagnostics::SelfCheckResults().size() >= 10);
	CHECK(Diagnostics::BenchmarkResults().size() == 8);

	// Counting starts after the checks: nothing should be alive now.
	{
		Subject<int> subject;
		subject.Select([](int x) { return x; }).Subscribe();
		subject.OnNext(1);
		CHECK(Detail::DiagnosticsData().onNextCount == 2);
		CHECK(Detail::DiagnosticsData().categories[static_cast<int>(Detail::DiagnosticsCategory::Observers)].liveCount >= 2);
	}
	CHECK(Detail::DiagnosticsData().categories[static_cast<int>(Detail::DiagnosticsCategory::Observers)].liveCount == 0);

	const std::string report = Diagnostics::WriteReport();
	CHECK(report.find("R3Cpp") != std::string::npos);
	CHECK(report.find("[6]") != std::string::npos);
	Diagnostics::Stop();
	CHECK_FALSE(Diagnostics::IsEnabled());
}

TEST_CASE("Diagnostics: disabled options do nothing")
{
	DiagnosticsOptions options;
	options.enabled = false;
	options.writeReportOnExit = false;
	Diagnostics::Start(options);
	CHECK_FALSE(Diagnostics::IsEnabled());
	Diagnostics::Stop();
}
