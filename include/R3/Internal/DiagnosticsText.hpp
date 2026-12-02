// R3Cpp - labels of the diagnostics report (English / 한국어 / 日本語).
// Copyright (c) 2026 jungminna03. MIT License.
// Saved as UTF-8 with BOM and written with u8 literals so the bytes stay UTF-8 on every compiler / code page.
#pragma once

namespace R3
{
	enum class DiagnosticsLanguage
	{
		English,
		Korean,
		Japanese,
	};
}

namespace R3::Detail
{
	enum class DiagnosticsTextId
	{
		Title,
		Generated,
		Version,
		BuildDebug,
		BuildRelease,
		Session,
		SecondsSinceStart,

		Summary,
		SelfCheck,
		Benchmark,
		BenchmarkNoteDebug,
		BenchmarkNoteRelease,
		Safety,
		SafetyOk,
		SafetyWarn,
		Memory,
		AliveNowPeak,
		LeakCheck,
		LeakNone,
		LeakSome,

		MemorySection,
		MemoryNote,
		ColCategory,
		ColAlive,
		ColPeak,
		ColCreated,
		ColBytesNow,
		ColBytesPeak,
		Total,
		CatObservers,
		CatObservables,
		CatSubscriptions,
		CatFrameWork,
		CatTimers,
		CatTasks,
		CatOther,

		SpeedSection,
		Frames,
		AverageMax,
		AtFrame,
		FrameWorkPerFrame,
		TimeAdvances,
		TimersFired,
		OnNextCalls,
		SubscribeCalls,
		PerFrame,

		SafetySection,
		Unhandled,
		Unobserved,
		FrameWorkThrew,
		DisposedUsed,
		RecentErrors,
		None,

		SelfCheckSection,
		Pass,
		Fail,
		NotRun,

		BenchmarkSection,
		ColCase,
		ColTime,
		ColThroughput,
		ColPeakMemory,
		ColVsLast,
		FirstRun,

		Disabled,
		Count,
	};

	inline const char* DiagnosticsText(DiagnosticsLanguage language, DiagnosticsTextId id)
	{
		struct Row
		{
			const char8_t* en;
			const char8_t* ko;
			const char8_t* ja;
		};
		static const Row rows[] = {
			{ u8"R3Cpp Diagnostics Report", u8"R3Cpp 진단 리포트", u8"R3Cpp 診断レポート" },
			{ u8"Generated", u8"작성 시각", u8"作成日時" },
			{ u8"R3Cpp", u8"R3Cpp 버전", u8"R3Cpp バージョン" },
			{ u8"Debug build", u8"디버그 빌드", u8"デバッグビルド" },
			{ u8"Release build", u8"릴리즈 빌드", u8"リリースビルド" },
			{ u8"Session", u8"측정 시간", u8"計測時間" },
			{ u8"s since Diagnostics::Start()", u8"초 (Diagnostics::Start() 이후)", u8"秒 (Diagnostics::Start() 以降)" },

			{ u8"[1] Summary", u8"[1] 요약", u8"[1] 概要" },
			{ u8"Self-check", u8"자체 점검", u8"セルフチェック" },
			{ u8"Benchmark", u8"벤치마크", u8"ベンチマーク" },
			{ u8"Debug build: compare runs with each other, not as absolute speed", u8"디버그 빌드: 절대 속도가 아니라 실행끼리 비교용", u8"デバッグビルド: 絶対速度ではなく実行同士の比較用" },
			{ u8"Release build", u8"릴리즈 빌드", u8"リリースビルド" },
			{ u8"Safety", u8"안정성", u8"安全性" },
			{ u8"OK (no errors recorded)", u8"정상 (기록된 오류 없음)", u8"正常 (記録されたエラーなし)" },
			{ u8"CHECK: errors were recorded (see [4])", u8"확인 필요: 오류가 기록됨 ([4] 참고)", u8"要確認: エラーが記録されました ([4] 参照)" },
			{ u8"Memory", u8"메모리", u8"メモリ" },
			{ u8"alive now / peak", u8"지금 살아 있음 / 최대", u8"現在 / ピーク" },
			{ u8"Leak check", u8"누수 점검", u8"リークチェック" },
			{ u8"OK: no R3 objects alive", u8"정상: 살아 있는 R3 객체 없음", u8"正常: 生存中の R3 オブジェクトなし" },
			{ u8"objects still alive at report time (leaks if the owners are already gone)", u8"개가 리포트 시점에 살아 있음 (주인이 이미 사라졌다면 누수)", u8"個がレポート時点で生存中 (所有者が既に無いならリーク)" },

			{ u8"[2] Memory (R3 objects only, exact bytes incl. shared_ptr control blocks)", u8"[2] 메모리 (R3 객체만, shared_ptr 제어 블록 포함 정확한 바이트)", u8"[2] メモリ (R3 オブジェクトのみ、shared_ptr 制御ブロック込みの正確なバイト数)" },
			{ u8"Peak includes the self-check / benchmark at Start() only if they ran before the game objects.", u8"최대값에는 Start()의 자체 점검 · 벤치마크 사용분은 빠져 있음.", u8"ピーク値には Start() のセルフチェック・ベンチマーク分は含まれません。" },
			{ u8"Category", u8"종류", u8"種類" },
			{ u8"Alive", u8"지금", u8"現在" },
			{ u8"Peak", u8"최대", u8"ピーク" },
			{ u8"Created", u8"누적 생성", u8"累計生成" },
			{ u8"Bytes now", u8"지금 바이트", u8"現在バイト" },
			{ u8"Bytes peak", u8"최대 바이트", u8"ピークバイト" },
			{ u8"Total", u8"합계", u8"合計" },
			{ u8"Observers", u8"옵저버", u8"オブザーバー" },
			{ u8"Observables", u8"옵저버블", u8"オブザーバブル" },
			{ u8"Subscriptions", u8"구독 슬롯", u8"購読スロット" },
			{ u8"Frame work", u8"프레임 작업", u8"フレーム作業" },
			{ u8"Timers", u8"타이머", u8"タイマー" },
			{ u8"UniTasks", u8"UniTask", u8"UniTask" },
			{ u8"Other", u8"기타", u8"その他" },

			{ u8"[3] Speed (game loop)", u8"[3] 속도 (게임 루프)", u8"[3] 速度 (ゲームループ)" },
			{ u8"Frames", u8"프레임", u8"フレーム" },
			{ u8"avg / max", u8"평균 / 최대", u8"平均 / 最大" },
			{ u8"at frame", u8"최대 발생 프레임", u8"最大のフレーム" },
			{ u8"Frame work items", u8"프레임 작업 수", u8"フレーム作業数" },
			{ u8"Time advances", u8"시간 진행", u8"時間の進行" },
			{ u8"Timers fired", u8"타이머 발동", u8"タイマー発火" },
			{ u8"OnNext calls", u8"OnNext 호출", u8"OnNext 呼び出し" },
			{ u8"Subscribe calls", u8"Subscribe 호출", u8"Subscribe 呼び出し" },
			{ u8"per frame", u8"프레임당", u8"フレームあたり" },

			{ u8"[4] Safety", u8"[4] 안정성", u8"[4] 安全性" },
			{ u8"Unhandled exceptions", u8"처리 안 된 예외", u8"未処理の例外" },
			{ u8"Unobserved UniTask failures", u8"아무도 안 받은 UniTask 실패", u8"誰も受け取らなかった UniTask の失敗" },
			{ u8"Frame work that threw", u8"예외를 던진 프레임 작업", u8"例外を投げたフレーム作業" },
			{ u8"Disposed object used", u8"Dispose된 객체 사용", u8"Dispose 済みオブジェクトの使用" },
			{ u8"Recent errors", u8"최근 오류", u8"最近のエラー" },
			{ u8"(none)", u8"(없음)", u8"(なし)" },

			{ u8"[5] Self-check (run at Start)", u8"[5] 자체 점검 (Start 때 실행)", u8"[5] セルフチェック (Start 時に実行)" },
			{ u8"PASS", u8"통과", u8"合格" },
			{ u8"FAIL", u8"실패", u8"失敗" },
			{ u8"not run", u8"실행 안 함", u8"未実行" },

			{ u8"[6] Benchmark (run at Start)", u8"[6] 벤치마크 (Start 때 실행)", u8"[6] ベンチマーク (Start 時に実行)" },
			{ u8"Case", u8"항목", u8"項目" },
			{ u8"Time", u8"시간", u8"時間" },
			{ u8"Throughput", u8"처리량", u8"スループット" },
			{ u8"Peak mem", u8"최대 메모리", u8"ピークメモリ" },
			{ u8"vs last run", u8"지난 실행 대비", u8"前回比" },
			{ u8"(first run)", u8"(첫 실행)", u8"(初回)" },

			{ u8"Diagnostics are disabled (DiagnosticsOptions::enabled = false).", u8"진단이 꺼져 있음 (DiagnosticsOptions::enabled = false).", u8"診断は無効です (DiagnosticsOptions::enabled = false)。" },
		};
		static_assert(sizeof(rows) / sizeof(rows[0]) == static_cast<int>(DiagnosticsTextId::Count), "label table size mismatch");

		const Row& row = rows[static_cast<int>(id)];
		const char8_t* text = (language == DiagnosticsLanguage::Korean) ? row.ko : (language == DiagnosticsLanguage::Japanese) ? row.ja : row.en;
		return reinterpret_cast<const char*>(text);
	}
}
