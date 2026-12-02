// R3Cpp - C++ port of Cysharp/R3 (https://github.com/Cysharp/R3)
// Copyright (c) 2024 Cysharp, Inc. / Copyright (c) 2026 jungminna03. MIT License.
#pragma once

#include <concepts>
#include <functional>
#include <initializer_list>
#include <memory>
#include <utility>
#include <vector>
#include "R3/Exceptions.hpp"
#include "R3/Internal/DiagnosticsCore.hpp"

namespace R3
{
	class DisposableBag;
	class CompositeDisposable;
	class CancellationToken;

	// .NET IDisposable. Dispose() must be idempotent.
	class IDisposable
	{
	public:
		virtual ~IDisposable() = default;
		virtual void Dispose() = 0;
	};

	// A cheap, copyable handle to an IDisposable (the C# "IDisposable reference").
	//   - Subscribe() returns this. Like C#, dropping it does NOT unsubscribe: put it in a DisposableBag / CompositeDisposable
	//     with AddTo(), or call Dispose() yourself.
	//   - Also hosts the C# static helpers: Disposable::Create, Disposable::Empty, Disposable::Combine.
	class Disposable
	{
	public:
		Disposable() noexcept = default;

		Disposable(std::nullptr_t) noexcept {}

		template <class D>
			requires std::derived_from<D, IDisposable>
		Disposable(std::shared_ptr<D> disposable) noexcept
			: m_disposable{ std::move(disposable) } {}

		void Dispose() const
		{
			if (m_disposable)
			{
				m_disposable->Dispose();
			}
		}

		bool IsEmpty() const noexcept { return !m_disposable; }
		explicit operator bool() const noexcept { return static_cast<bool>(m_disposable); }

		const std::shared_ptr<IDisposable>& Get() const noexcept { return m_disposable; }

		// R3: subscription.AddTo(ref bag) / AddTo(compositeDisposable) / AddTo(cancellationToken). Returns this handle.
		Disposable AddTo(DisposableBag& bag) const;
		Disposable AddTo(CompositeDisposable& composite) const;
		Disposable AddTo(const CancellationToken& cancellationToken) const;

		// ---- static helpers (C#: Disposable.Xxx) ----

		// A disposable that does nothing (C#: Disposable.Empty).
		static const Disposable Empty;

		// Runs onDispose once, on the first Dispose().
		static Disposable Create(std::function<void()> onDispose);

		// Disposes all of them together.
		static Disposable Combine(std::initializer_list<Disposable> disposables);
		static Disposable Combine(std::vector<Disposable> disposables);

		friend bool operator==(const Disposable& a, const Disposable& b) noexcept { return a.m_disposable == b.m_disposable; }

	private:
		std::shared_ptr<IDisposable> m_disposable;
	};

	namespace Detail
	{
		class AnonymousDisposable final : public IDisposable
		{
		public:
			explicit AnonymousDisposable(std::function<void()> onDispose)
				: m_onDispose{ std::move(onDispose) } {}

			void Dispose() override
			{
				if (auto onDispose = std::exchange(m_onDispose, nullptr))
				{
					onDispose();
				}
			}

		private:
			std::function<void()> m_onDispose;
		};

		class CombinedDisposable final : public IDisposable
		{
		public:
			explicit CombinedDisposable(std::vector<Disposable> disposables)
				: m_disposables{ std::move(disposables) } {}

			void Dispose() override
			{
				auto disposables = std::exchange(m_disposables, {});
				for (const Disposable& disposable : disposables)
				{
					disposable.Dispose();
				}
			}

		private:
			std::vector<Disposable> m_disposables;
		};
	}

	inline const Disposable Disposable::Empty{};

	inline Disposable Disposable::Create(std::function<void()> onDispose)
	{
		return Disposable{ Detail::MakeShared<Detail::AnonymousDisposable>(std::move(onDispose)) };
	}

	inline Disposable Disposable::Combine(std::initializer_list<Disposable> disposables)
	{
		return Combine(std::vector<Disposable>{ disposables });
	}

	inline Disposable Disposable::Combine(std::vector<Disposable> disposables)
	{
		return Disposable{ Detail::MakeShared<Detail::CombinedDisposable>(std::move(disposables)) };
	}

	// Holds one disposable, assigned at most once. Disposing it disposes the held one; assigning after Dispose() disposes
	// the assigned one immediately (R3: SingleAssignmentDisposable).
	class SingleAssignmentDisposable final : public IDisposable
	{
	public:
		bool IsDisposed() const noexcept { return m_disposed; }

		// C#: Disposable { get; set; }
		R3::Disposable Disposable() const noexcept { return m_current; }

		void Disposable(R3::Disposable disposable)
		{
			if (m_disposed)
			{
				disposable.Dispose();
				return;
			}
			if (m_assigned)
			{
				throw InvalidOperationException{ "SingleAssignmentDisposable: Disposable is already assigned." };
			}
			m_assigned = true;
			m_current = std::move(disposable);
		}

		void Dispose() override
		{
			if (m_disposed)
			{
				return;
			}
			m_disposed = true;
			// Release the reference so that subscription chains do not keep each other alive after Dispose().
			std::exchange(m_current, R3::Disposable{}).Dispose();
		}

	private:
		R3::Disposable m_current;
		bool m_assigned = false;
		bool m_disposed = false;
	};

	// Holds one disposable that can be replaced; replacing disposes the previous one (R3: SerialDisposable).
	class SerialDisposable final : public IDisposable
	{
	public:
		bool IsDisposed() const noexcept { return m_disposed; }

		// C#: Disposable { get; set; }
		R3::Disposable Disposable() const noexcept { return m_current; }

		void Disposable(R3::Disposable disposable)
		{
			if (m_disposed)
			{
				disposable.Dispose();
				return;
			}
			std::exchange(m_current, std::move(disposable)).Dispose();
		}

		void Dispose() override
		{
			if (m_disposed)
			{
				return;
			}
			m_disposed = true;
			std::exchange(m_current, R3::Disposable{}).Dispose();
		}

	private:
		R3::Disposable m_current;
		bool m_disposed = false;
	};

	// Just remembers whether it was disposed (R3: BooleanDisposable).
	class BooleanDisposable final : public IDisposable
	{
	public:
		bool IsDisposed() const noexcept { return m_disposed; }
		void Dispose() override { m_disposed = true; }

	private:
		bool m_disposed = false;
	};
}

#include "R3/CompositeDisposable.hpp"
#include "R3/CancellationToken.hpp"
