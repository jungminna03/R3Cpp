// A console "game loop" showing the R3Cpp + UniTask style:
// a MetaGame written top-to-bottom with co_await, core loops that return where to go next,
// and input as observable streams. Inputs are scripted so the example runs by itself.

#include <R3.hpp>
#include <cstdio>
#include <string>

using namespace std::chrono_literals;

enum class SceneResult
{
	Title,
	Ingame,
	Quit,
};

// Input as streams (in a real game, fed from the engine every frame).
struct Input
{
	R3::Subject<R3::Unit> submit;
	R3::Subject<R3::Unit> cancel;
};

R3::UniTask<SceneResult> RunTitle(Input& input, R3::CancellationToken ct)
{
	std::puts("[Title] Press Submit to play, Cancel to quit");
	// "Which comes first" as a value, then await it.
	co_return co_await R3::Observable<>::Merge(
		input.submit.Select([](R3::Unit) { return SceneResult::Ingame; }),
		input.cancel.Select([](R3::Unit) { return SceneResult::Quit; })).FirstAsync(ct);
}

R3::UniTask<SceneResult> RunIngame(Input& input, R3::CancellationToken ct)
{
	std::puts("[Ingame] playing... (Cancel = back to title)");
	co_await R3::UniTask<>::Delay(1s, ct);
	std::puts("[Ingame] one second passed");
	co_await input.cancel.FirstAsync(ct);
	co_return SceneResult::Title;
}

R3::UniTask<> RunMetaGame(Input& input, R3::CancellationToken ct)
{
	SceneResult next = SceneResult::Title;
	while (next != SceneResult::Quit)
	{
		switch (next)
		{
		case SceneResult::Title:
			next = co_await RunTitle(input, ct);
			break;
		case SceneResult::Ingame:
			next = co_await RunIngame(input, ct);
			break;
		default:
			break;
		}
	}
	std::puts("[MetaGame] quit");
}

int main()
{
	auto frame = std::make_shared<R3::ManualFrameProvider>();
	auto time = std::make_shared<R3::ManualTimeProvider>();
	R3::ObservableSystem::DefaultFrameProvider(frame);
	R3::ObservableSystem::DefaultTimeProvider(time);

	Input input;
	R3::CancellationTokenSource appLifetime;
	R3::UniTask<> game = RunMetaGame(input, appLifetime.Token());

	// Scripted input: frame -> action
	const auto press = [&](int frameIndex) {
		switch (frameIndex)
		{
		case 2: input.submit.OnNext(R3::Unit::Default); break;  // title -> ingame
		case 90: input.cancel.OnNext(R3::Unit::Default); break; // ingame -> title
		case 95: input.cancel.OnNext(R3::Unit::Default); break; // title -> quit
		default: break;
		}
	};

	for (int i = 0; i < 120 && !game.IsCompleted(); ++i)
	{
		time->Advance(1.0 / 60.0);
		frame->Advance();
		press(i);
	}

	game.GetResult();
	return 0;
}
