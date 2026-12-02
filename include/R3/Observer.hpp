// R3Cpp - C++ port of Cysharp/R3 (https://github.com/Cysharp/R3)
// Copyright (c) 2024 Cysharp, Inc. / Copyright (c) 2026 jungminna03. MIT License.
#pragma once

#include <exception>
#include <functional>
#include <memory>
#include <type_traits>
#include "R3/Disposable.hpp"
#include "R3/ObservableSystem.hpp"
#include "R3/Result.hpp"

namespace R3
{
	template <class T>
	class ObservableBase;

	// R3 Observer<T>. Receives OnNext / OnErrorResume / OnCompleted and is itself the subscription (IDisposable).
	//   - OnNext that throws is routed to OnErrorResume; the stream keeps going (R3 semantics).
	//   - After OnCompleted the observer disposes itself (and its upstream subscription).
	//   - Always create observers with std::make_shared.
	template <class T>
	class Observer : public IDisposable, public std::enable_shared_from_this<Observer<T>>, public Detail::ObserverTag
	{
	public:
		Observer() = default;
		Observer(const Observer&) = delete;
		Observer& operator=(const Observer&) = delete;

		bool IsDisposed() const noexcept { return m_disposed; }

		void OnNext(const T& value)
		{
			if (m_disposed || m_calledOnCompleted)
			{
				return;
			}
			if (Detail::DiagnosticsEnabled())
			{
				++Detail::DiagnosticsData().onNextCount;
			}
			const auto keepAlive = this->weak_from_this().lock();
			try
			{
				OnNextCore(value);
			}
			catch (...)
			{
				OnErrorResume(std::current_exception());
			}
		}

		void OnErrorResume(std::exception_ptr error)
		{
			if (m_disposed || m_calledOnCompleted)
			{
				return;
			}
			const auto keepAlive = this->weak_from_this().lock();
			try
			{
				OnErrorResumeCore(std::move(error));
			}
			catch (...)
			{
				Detail::PublishUnhandledException(std::current_exception());
			}
		}

		void OnCompleted(Result result = Result::Success)
		{
			if (m_calledOnCompleted)
			{
				return;
			}
			m_calledOnCompleted = true;
			if (m_disposed)
			{
				return;
			}
			const auto keepAlive = this->weak_from_this().lock();
			bool disposeOnFinally = AutoDisposeOnCompleted();
			try
			{
				OnCompletedCore(std::move(result));
			}
			catch (...)
			{
				disposeOnFinally = true;
				Detail::PublishUnhandledException(std::current_exception());
			}
			if (disposeOnFinally)
			{
				Dispose();
			}
		}

		void Dispose() final
		{
			if (m_disposed)
			{
				return;
			}
			m_disposed = true;
			const auto keepAlive = this->weak_from_this().lock();
			DisposeCore();                // dispose self
			m_sourceSubscription.Dispose(); // dispose attached parent
		}

		// C++ only. Called when the source is destroyed without completing (C# would let the GC collect the chain).
		// Disposes this observer; operators also release the observers after them, so no reference cycle is left.
		virtual void OnSourceReleased() { Dispose(); }

	protected:
		virtual void OnNextCore(const T& value) = 0;
		virtual void OnErrorResumeCore(std::exception_ptr error) = 0;
		virtual void OnCompletedCore(Result result) = 0;
		virtual void DisposeCore() {}

		// Disable to keep the observer (and the subscription) after OnCompleted.
		virtual bool AutoDisposeOnCompleted() const { return true; }

	private:
		friend class ObservableBase<T>;

		SingleAssignmentDisposable m_sourceSubscription;
		bool m_calledOnCompleted = false;
		bool m_disposed = false;
	};

	namespace Detail
	{
		// Calls f(value), or f() when f takes no argument (handy for Observable<Unit>).
		template <class F, class T>
		void InvokeOnNext(F& f, const T& value)
		{
			if constexpr (std::is_invocable_v<F&, const T&>)
			{
				f(value);
			}
			else
			{
				static_assert(std::is_invocable_v<F&>, "onNext must be callable as f(const T&) or f().");
				f();
			}
		}

		template <class F>
		void InvokeOnCompleted(F& f, const Result& result)
		{
			if constexpr (std::is_invocable_v<F&, const Result&>)
			{
				f(result);
			}
			else
			{
				static_assert(std::is_invocable_v<F&>, "onCompleted must be callable as f(Result) or f().");
				f();
			}
		}

		inline void DefaultOnErrorResume(std::exception_ptr error)
		{
			PublishUnhandledException(std::move(error));
		}

		inline void DefaultOnCompleted(const Result& result)
		{
			if (result.IsFailure())
			{
				PublishUnhandledException(result.Exception());
			}
		}

		// The observer created by Subscribe(lambdas...).
		template <class T, class OnNext, class OnErrorResume, class OnCompleted>
		class AnonymousObserver final : public Observer<T>
		{
		public:
			AnonymousObserver(OnNext onNext, OnErrorResume onErrorResume, OnCompleted onCompleted)
				: m_onNext{ std::move(onNext) }, m_onErrorResume{ std::move(onErrorResume) }, m_onCompleted{ std::move(onCompleted) } {}

		protected:
			void OnNextCore(const T& value) override { InvokeOnNext(m_onNext, value); }
			void OnErrorResumeCore(std::exception_ptr error) override { m_onErrorResume(std::move(error)); }
			void OnCompletedCore(Result result) override { InvokeOnCompleted(m_onCompleted, result); }

		private:
			OnNext m_onNext;
			OnErrorResume m_onErrorResume;
			OnCompleted m_onCompleted;
		};

		template <class T, class OnNext, class OnErrorResume, class OnCompleted>
		std::shared_ptr<Observer<T>> MakeAnonymousObserver(OnNext&& onNext, OnErrorResume&& onErrorResume, OnCompleted&& onCompleted)
		{
			return Detail::MakeShared<AnonymousObserver<T, std::decay_t<OnNext>, std::decay_t<OnErrorResume>, std::decay_t<OnCompleted>>>(
				std::forward<OnNext>(onNext), std::forward<OnErrorResume>(onErrorResume), std::forward<OnCompleted>(onCompleted));
		}

		// Base for operator observers that forward OnErrorResume / OnCompleted to the downstream observer unchanged.
		template <class TIn, class TOut>
		class ForwardingObserver : public Observer<TIn>
		{
		public:
			explicit ForwardingObserver(std::shared_ptr<Observer<TOut>> observer)
				: m_observer{ std::move(observer) } {}

			void OnSourceReleased() override
			{
				auto downstream = m_observer;
				this->Dispose();
				if (downstream)
				{
					downstream->OnSourceReleased();
				}
			}

		protected:
			void OnErrorResumeCore(std::exception_ptr error) override { m_observer->OnErrorResume(std::move(error)); }
			void OnCompletedCore(Result result) override { m_observer->OnCompleted(std::move(result)); }

			std::shared_ptr<Observer<TOut>> m_observer;
		};
	}
}
