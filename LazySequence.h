#ifndef LAZY_SEQUENCE_H
#define LAZY_SEQUENCE_H

#include <functional>
#include <memory>

#include "Sequence.h"
#include "ArraySequence.h"
#include "Exception.h"

template <typename T>
class LazySequence;

// Отмечаем, конечная это последовательность или она тянется бесконечно.
enum class Cardinality { Finite, Infinite };

template <typename T>
class LazySequence : public Sequence<T> {
public:
    using GeneratorFunc = std::function<T(Sequence<T>&, int)>;

    // --- Как создаем ленивые последовательности ---

    // Пустой вариант: держим массив, генератора нет, считаем, что она конечная.
    LazySequence()
        : materialized_(std::make_unique<ArraySequence<T>>()),
          generator_(nullptr),
          cardinality_(Cardinality::Finite) {}

    // Оборачиваем уже готовую последовательность в ленивую оболочку.
    explicit LazySequence(const Sequence<T>& sequence)
        : materialized_(std::make_unique<ArraySequence<T>>()),
          generator_(nullptr),
          cardinality_(Cardinality::Finite) {
        for (int i = 0; i < sequence.GetLength(); ++i) {
            materialized_->Append(sequence.Get(i));
        }
    }

    // Основной конструктор: передаем генератор, префикс и пометку конечности.
    LazySequence(
        GeneratorFunc generator,
        std::unique_ptr<Sequence<T>> prefix,
        Cardinality cardinality = Cardinality::Infinite)
        : materialized_(std::move(prefix)),
          generator_(generator),
          cardinality_(cardinality) {
        if (!materialized_) {
            materialized_ = std::make_unique<ArraySequence<T>>();
        }
    }

    // --- Доступ к данным ---

    // Первый элемент. Если его нет, дотягиваем через генератор.
    T& GetFirst() override {
        return Get(0);
    }

    // Последний элемент. Для бесконечных последовательностей это запрещено.
    T& GetLast() override {
        if (cardinality_ == Cardinality::Infinite) {
            throw SetException(except_type::OperationNotSupported);
        }
        return materialized_->Get(materialized_->GetLength() - 1);
    }

    // Берем элемент по индексу. При нехватке данных генерируем новые.
    T& Get(int index) override {
        if (index < 0) throw SetException(except_type::IndexOutOfRange);

        if (index >= GetMaterializedCount()) {
            if (!generator_) throw SetException(except_type::IndexOutOfRange);
            materialize_up_to(index);
        }
        return materialized_->Get(index);
    }

    // Длина: для бесконечности показываем только посчитанный хвост.
    int GetLength() override {
        if (cardinality_ == Cardinality::Infinite) {
            return GetMaterializedCount();
        }
        return materialized_->GetLength();
    }

    // Подотрезок. Для бесконечности берем только то, что уже доступно.
    Sequence<T>* GetSubSequence(int startIndex, int endIndex) override {
        if (startIndex < 0 || endIndex < startIndex || (cardinality_ == Cardinality::Finite && endIndex >= GetLength())) {
            throw SetException(except_type::IndexOutOfRange);
        }

        auto sub_seq = new ArraySequence<T>();
        for (int i = startIndex; i <= endIndex; ++i) {
            sub_seq->Append(Get(i));
        }
        return sub_seq;
    }

    // --- Мутирующие методы создают новую ленивую обертку ---

    // Кладем элемент в конец.
    Sequence<T>* Append(T item) override {
        if (generator_) throw SetException(except_type::OperationNotSupported);

        auto new_materialized = clone_materialized_prefix();
        new_materialized->Append(item);
        return create_from_prefix(std::move(new_materialized));
    }

    // Кладем в начало.
    Sequence<T>* Prepend(T item) override {
        if (generator_) throw SetException(except_type::OperationNotSupported);

        auto new_materialized = clone_materialized_prefix();
        new_materialized->Prepend(item);
        return create_from_prefix(std::move(new_materialized));
    }

    // Вставляем внутрь.
    Sequence<T>* InsertAt(T item, int index) override {
        if (generator_) throw SetException(except_type::OperationNotSupported);

        auto new_materialized = clone_materialized_prefix();
        new_materialized->InsertAt(item, index);
        return create_from_prefix(std::move(new_materialized));
    }

    // Склеиваем с другой последовательностью (только если она конечна).
    Sequence<T>* Concat(Sequence<T>* list) override {
        if (cardinality_ == Cardinality::Infinite) {
            throw SetException(except_type::OperationNotSupported);
        }

        auto new_materialized = clone_materialized_prefix();
        for (int i = 0; i < list->GetLength(); ++i) {
            new_materialized->Append(list->Get(i));
        }
        return create_from_prefix(std::move(new_materialized));
    }

    // Обновляем значение в уже посчитанном префиксе.
    LazySequence<T>* Set(int index, T item) {
        if (index < 0 || index >= GetMaterializedCount()) {
             throw SetException(except_type::IndexOutOfRange);
        }
        auto new_materialized = clone_materialized_prefix();
        auto* arr_seq = dynamic_cast<ArraySequence<T>*>(new_materialized.get());
        if (arr_seq == nullptr) {
            throw SetException(except_type::OperationNotSupported);
        }
        arr_seq->Set(index, item);
        return create_from_prefix(std::move(new_materialized));
    }

    // --- Служебные методы ---

    // Сколько элементов реально посчитали.
    int GetMaterializedCount() const { return materialized_->GetLength(); }
    // Храним отметку: конечная или бесконечная.
    Cardinality GetCardinality() const { return cardinality_; }

    // map: применяем функцию к каждому элементу на лету.
    template <typename T2>
    std::unique_ptr<LazySequence<T2>> Map(std::function<T2(T)> func) {
        auto new_generator = [this, func](Sequence<T2>&, int index) -> T2 {
            return func(this->Get(index));
        };
        return std::make_unique<LazySequence<T2>>(new_generator, std::make_unique<ArraySequence<T2>>(), this->cardinality_);
    }

    // where: фильтруем элементы по предикату.
    std::unique_ptr<LazySequence<T>> Where(std::function<bool(T)> predicate) {
        auto source_index_tracker = std::make_shared<int>(-1);

        auto new_generator = [this, predicate, source_index_tracker](Sequence<T>&, int) -> T {
            int current_source_index = *source_index_tracker + 1;

            while (true) {
                if (this->cardinality_ == Cardinality::Finite && current_source_index >= this->GetLength()) {
                    throw SetException(except_type::IndexOutOfRange);
                }

                T item = this->Get(current_source_index);

                if (predicate(item)) {
                    *source_index_tracker = current_source_index;
                    return item;
                }
                current_source_index++;
            }
        };

        return std::make_unique<LazySequence<T>>(new_generator, std::make_unique<ArraySequence<T>>(), this->cardinality_);
    }

private:
    // Храним уже посчитанные значения.
    mutable std::unique_ptr<Sequence<T>> materialized_;

    // Правило генерации следующего элемента.
    GeneratorFunc generator_;

    // Пометка конечности.
    Cardinality cardinality_;

    std::unique_ptr<Sequence<T>> clone_materialized_prefix() const {
        auto copy = std::make_unique<ArraySequence<T>>();
        for (int i = 0; i < GetMaterializedCount(); ++i) {
            copy->Append(materialized_->Get(i));
        }
        return copy;
    }

    LazySequence<T>* create_from_prefix(std::unique_ptr<Sequence<T>> prefix) const {
        return new LazySequence<T>(generator_, std::move(prefix), cardinality_);
    }

    // Дотягиваем элементы до нужного индекса, вызывая генератор по очереди.
    void materialize_up_to(int index) const {
        int current_size = GetMaterializedCount();
        for (int i = current_size; i <= index; ++i) {
            materialized_->Append(generator_(*materialized_, i));
        }
    }

    // Копирование запрещено, чтобы не путаться с владением.
    LazySequence(const LazySequence&) = delete;
    LazySequence& operator=(const LazySequence&) = delete;
};

#endif
