// R3Cpp - C++ port of Cysharp/R3 (https://github.com/Cysharp/R3)
// Copyright (c) 2024 Cysharp, Inc. / Copyright (c) 2026 jungminna03. MIT License.
#pragma once

#include "R3/Observable.hpp"
#include "R3/Subject.hpp"

namespace R3
{
	namespace Detail
	{
		template <class T>
		class ReactivePropertyCore : public ObservableBase<T>
		{
		public:
			explicit ReactivePropertyCore(T value)
				: m_value{ std::move(value) } {}

			const T& CurrentValue() const noexcept { return m_value; }

			// Value setter: ignores an equal value (R3 uses EqualityComparer<T>.Default).
			void SetValue(T value)
			{
				if constexpr (std::equality_comparable<T>)
				{
					if (m_value == value)
					{
						return;
					}
				}
				OnNext(std::move(value));
			}

			// Always notifies (R3: ReactiveProperty.OnNext).
			void OnNext(T value)
			{
				m_observers.ThrowIfDisposed();
				if (m_observers.IsCompleted())
				{
					return;
				}
				m_value = std::move(value);
				m_observers.PublishOnNext(m_value);
			}

			void ForceNotify() { OnNext(m_value); }

			void OnErrorResume(std::exception_ptr error)
			{
				m_observers.ThrowIfDisposed();
				if (m_observers.IsCompleted())
				{
					return;
				}
				m_observers.PublishOnErrorResume(error);
			}

			void OnCompleted(Result result)
			{
				m_observers.PublishOnCompleted(result);
			}

			virtual void Dispose(bool callOnCompleted) { m_observers.Dispose(callOnCompleted); }
			bool IsDisposed() const noexcept { return m_observers.IsDisposed(); }

		protected:
			Disposable SubscribeCore(std::shared_ptr<Observer<T>> observer) override
			{
				m_observers.ThrowIfDisposed();
				if (m_observers.IsCompleted())
				{
					observer->OnCompleted(m_observers.CompletedResult());
					return Disposable::Empty;
				}
				observer->OnNext(m_value); // ReactiveProperty sends the current value on subscribe
				return m_observers.Add(std::move(observer));
			}

		private:
			T m_value;
			ObserverList<T> m_observers;
		};

		// ToReadOnlyReactiveProperty: a property that follows a source and keeps its subscription.
		template <class T>
		class SourcedReactivePropertyCore final : public ReactivePropertyCore<T>
		{
		public:
			using ReactivePropertyCore<T>::ReactivePropertyCore;

			~SourcedReactivePropertyCore() override { m_sourceSubscription.Dispose(); }

			void Connect(const Observable<T>& source)
			{
				std::weak_ptr<ObservableBase<T>> weakSelf = this->shared_from_this();
				m_sourceSubscription = source.Subscribe(
					[weakSelf](const T& value) {
						if (auto self = weakSelf.lock())
						{
							static_cast<SourcedReactivePropertyCore&>(*self).SetValue(value);
						}
					},
					[weakSelf](std::exception_ptr error) {
						if (auto self = weakSelf.lock())
						{
							static_cast<SourcedReactivePropertyCore&>(*self).OnErrorResume(std::move(error));
						}
					},
					[weakSelf](const Result& result) {
						if (auto self = weakSelf.lock())
						{
							static_cast<SourcedReactivePropertyCore&>(*self).OnCompleted(result);
						}
					});
			}

			void Dispose(bool callOnCompleted) override
			{
				m_sourceSubscription.Dispose();
				ReactivePropertyCore<T>::Dispose(callOnCompleted);
			}

		private:
			Disposable m_sourceSubscription;
		};
	}

	// R3 ReadOnlyReactiveProperty<T>: an observable with a current value. Subscribing sends the current value first.
	template <class T>
	class ReadOnlyReactiveProperty : public Observable<T>
	{
	public:
		const T& CurrentValue() const noexcept { return Core().CurrentValue(); }

		void Dispose(bool callOnCompleted = true) const { Core().Dispose(callOnCompleted); }
		bool IsDisposed() const noexcept { return Core().IsDisposed(); }

		Observable<T> AsObservable() const { return Observable<T>{ this->m_source }; }

	protected:
		template <class D>
		explicit ReadOnlyReactiveProperty(std::shared_ptr<D> core)
			: Observable<T>{ std::move(core) } {}

		Detail::ReactivePropertyCore<T>& Core() const noexcept { return static_cast<Detail::ReactivePropertyCore<T>&>(*this->m_source); }

		template <class U>
		friend class Observable;
	};

	// R3 ReactiveProperty<T>: a value you can set and observe. A handle: copies share the same property.
	//   ReactiveProperty<int> hp{ 100 };
	//   hp.Subscribe([](int x) { ... });   // receives 100 now, then changes
	//   hp.Value(80);                      // C#: hp.Value = 80
	template <class T>
	class ReactiveProperty : public ReadOnlyReactiveProperty<T>
	{
	public:
		ReactiveProperty()
			requires std::default_initializable<T>
			: ReactiveProperty{ T{} } {}

		explicit ReactiveProperty(T value)
			: ReadOnlyReactiveProperty<T>{ Detail::MakeShared<Detail::ReactivePropertyCore<T>>(std::move(value)) } {}

		// C#: Value { get; set; } (setting an equal value does nothing)
		const T& Value() const noexcept { return this->Core().CurrentValue(); }
		void Value(T value) const { this->Core().SetValue(std::move(value)); }

		void OnNext(T value) const { this->Core().OnNext(std::move(value)); }
		void OnErrorResume(std::exception_ptr error) const { this->Core().OnErrorResume(std::move(error)); }
		void OnCompleted(Result result = Result::Success) const { this->Core().OnCompleted(std::move(result)); }
		void ForceNotify() const { this->Core().ForceNotify(); }

		ReadOnlyReactiveProperty<T> ToReadOnlyReactiveProperty() const { return *this; }
	};

	template <class T>
	ReadOnlyReactiveProperty<T> Observable<T>::ToReadOnlyReactiveProperty(T initialValue) const
	{
		ThrowIfNull();
		auto core = Detail::MakeShared<Detail::SourcedReactivePropertyCore<T>>(std::move(initialValue));
		core->Connect(*this);
		return ReadOnlyReactiveProperty<T>{ core };
	}
}
