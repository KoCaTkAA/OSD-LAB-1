#ifndef STREAM_H_
#define STREAM_H_

#include <fstream>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include "Sequence.h"
#include "LazySequence.h"
#include "Exception.h"

// Поток только на чтение: может ходить по Sequence, LazySequence или файлу.
template <class T>
class ReadOnlyStream {
 public:
  // Источник — обычная последовательность
  explicit ReadOnlyStream(Sequence<T>* seq)
      : source_type_(SourceType::Sequence),
        sequence_(seq, [](Sequence<T>*) {}) {}

  // Источник — ленивый список.
  explicit ReadOnlyStream(LazySequence<T>* seq)
      : source_type_(SourceType::LazySequence),
        lazy_sequence_(seq, [](LazySequence<T>*) {}) {}

  // Источник — файл. Передаем путь и функцию, как строку превратить в T.
  ReadOnlyStream(std::string file_path,
                 std::function<T(const std::string&)> deserializer)
      : source_type_(SourceType::File),
        file_path_(std::move(file_path)),
        deserializer_(std::move(deserializer)) {}

  ReadOnlyStream(const ReadOnlyStream<T>& other) = default;

  // Открываем файл, если работаем с диском.
  void Open() {
    if (source_type_ == SourceType::File && !file_.is_open()) {
      file_.open(file_path_);
      if (!file_) {
        throw std::runtime_error("Не удалось открыть файл: " + file_path_);
      }
    }
  }

  // Закрываем файл при необходимости.
  void Close() {
    if (file_.is_open()) {
      file_.close();
    }
  }

  // Проверяем, кончился ли поток.
  bool IsEndOfStream() const {
    switch (source_type_) {
      case SourceType::Sequence:
        return sequence_ == nullptr ||
               position_ >= static_cast<size_t>(sequence_->GetLength());
      case SourceType::LazySequence:
        return lazy_sequence_ == nullptr || lazy_end_reached_;
      case SourceType::File:
        if (!file_.is_open()) return false;
        return file_.peek() == EOF;
    }
    return true;
  }

  // Читаем следующий элемент.
  T Read() {
    switch (source_type_) {
      case SourceType::Sequence: {
        if (IsEndOfStream()) throw SetException(except_type::EndOfStream);
        T& value = sequence_->Get(static_cast<int>(position_));
        ++position_;
        return value;
      }
      case SourceType::LazySequence: {
        if (lazy_sequence_ == nullptr) throw SetException(except_type::EndOfStream);
        try {
          T value = lazy_sequence_->Get(static_cast<int>(position_));
          ++position_;
          return value;
        } catch (const std::exception&) {
          lazy_end_reached_ = true;
          throw SetException(except_type::EndOfStream);
        }
      }
      case SourceType::File: {
        if (!file_.is_open()) throw std::runtime_error("Поток не открыт");
        std::string line;
        if (!std::getline(file_, line)) {
          throw SetException(except_type::EndOfStream);
        }
        ++position_;
        return deserializer_(line);
      }
    }
    throw SetException(except_type::NotImplemented);
  }

  // Текущая позиция (сколько уже прочитали).
  size_t GetPosition() const { return position_; }

  // Можно ли скакать по индексу назад/вперед без чтения (только обычная последовательность).
  bool IsCanSeek() const { return source_type_ == SourceType::Sequence; }

  // Можно ли перемотать назад (тоже только для Sequence).
  bool IsCanGoBack() const { return source_type_ == SourceType::Sequence; }

  // Перемотка на нужный индекс. Для ленивых и файлов дочитываем до указанного места.
  size_t Seek(size_t index) {
    if (source_type_ == SourceType::Sequence) {
      position_ = std::min(
          index, static_cast<size_t>(sequence_ ? sequence_->GetLength() : 0));
      return position_;
    }

    if (index < position_) {
      return position_;
    }

    while (position_ < index && !IsEndOfStream()) {
      try {
        Read();
      } catch (const SetException&) {
        break;
      }
    }
    return position_;
  }

 private:
  enum class SourceType { Sequence, LazySequence, File };

  SourceType source_type_;
  std::shared_ptr<Sequence<T>> sequence_;
  std::shared_ptr<LazySequence<T>> lazy_sequence_;

  std::string file_path_;
  std::function<T(const std::string&)> deserializer_;
  mutable std::ifstream file_;

  size_t position_ = 0;
  mutable bool lazy_end_reached_ = false;
};

// Поток только на запись: либо пишем в Sequence, либо сбрасываем в файл.
template <class T>
class WriteOnlyStream {
 public:
  explicit WriteOnlyStream(Sequence<T>* seq)
      : sink_type_(SinkType::Sequence),
        sequence_(seq, [](Sequence<T>*) {}) {}

  WriteOnlyStream(std::string file_path,
                  std::function<std::string(const T&)> serializer)
      : sink_type_(SinkType::File),
        file_path_(std::move(file_path)),
        serializer_(std::move(serializer)) {}

  // Открываем файл перед записью.
  void Open() {
    if (sink_type_ == SinkType::File && !file_.is_open()) {
      file_.open(file_path_, std::ios::out | std::ios::trunc);
      if (!file_) {
        throw std::runtime_error("Не удалось открыть файл для записи: " +
                                 file_path_);
      }
    }
  }

  // Закрываем файл, если он был.
  void Close() {
    if (file_.is_open()) {
      file_.close();
    }
  }

  // Пишем элемент и возвращаем новую позицию.
  size_t Write(const T& item) {
    switch (sink_type_) {
      case SinkType::Sequence:
        if (sequence_ == nullptr) {
          throw std::runtime_error("Не настроен приемник-список");
        }
        sequence_->Append(item);
        break;
      case SinkType::File:
        if (!file_.is_open()) {
          throw std::runtime_error("Поток не открыт");
        }
        file_ << serializer_(item) << '\n';
        break;
    }
    return ++position_;
  }

  // Текущая позиция записи.
  size_t GetPosition() const { return position_; }

 private:
  enum class SinkType { Sequence, File };

  SinkType sink_type_;
  std::shared_ptr<Sequence<T>> sequence_;

  std::string file_path_;
  std::function<std::string(const T&)> serializer_;
  std::ofstream file_;

  size_t position_ = 0;
};

#endif
