#ifndef TURING_MACHINE_H_
#define TURING_MACHINE_H_

#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include "LazySequence.h"
#include "Stream.h"

// Структура правила перехода
struct TuringRule {
  std::string currentState;                             // текущее состояние машины
  char readSymbol;                                      // символ, который читает машина
  std::string newState;                                 // новое состояние машины                   
  char writeSymbol;                                     // символ, который записывает машина  
  int moveDirection;                                    // направление головки  -1 налево, 0 стоим, +1 направо
};

// Класс ленты: две ленивые последовательности влево и вправо от головы
class TuringTape {
 public:
  // Конструктор
  explicit TuringTape(char blank_symbol = '_',
                      const std::string& input = "",
                      int head_position = 0)
      : head_position_(head_position),
        blank_symbol_(blank_symbol),
        right_tape_(CreateBlankTape(blank_symbol)),
        left_tape_(CreateBlankTape(blank_symbol)) {
    LoadInput(input);
  }
  // Чтение символа под головкой
  char Read() { return ReadAt(head_position_); }
  char Read() const { return ReadAt(head_position_); }
  // Просмотр символа по индексу
  char Peek(int absolute_index) const { return ReadAt(absolute_index); }
  // Запись символа под головкой
  void Write(char symbol) { WriteAt(head_position_, symbol); }
  // Сдвиг головки
  void Move(int direction) { head_position_ += direction; }
  // Получить индекс головки
  int HeadPosition() const { return head_position_; }
  // Получить участок ленты вокруг головки
  std::string GetView(int radius) const {
    std::ostringstream out;
    for (int offset = -radius; offset <= radius; ++offset) {
      int absolute_index = head_position_ + offset;
      char symbol = ReadAt(absolute_index);
      if (offset == 0) {
        out << '[' << symbol << ']';
      } else {
        out << ' ' << symbol << ' ';
      }
    }
    return out.str();
  }

 private:
  std::shared_ptr<LazySequence<char>> right_tape_;    // положительная часть ленты
  std::shared_ptr<LazySequence<char>> left_tape_;     // отрицательная часть ленты
  int head_position_;                                 // позиция головы         
  char blank_symbol_;                                 // пустая ячейка

  // Создаем бесконечную ленту, забитую пустыми ячейками
  std::shared_ptr<LazySequence<char>> CreateBlankTape(char blank) const {
    auto prefix = std::make_unique<ArraySequence<char>>();
    prefix->Append(blank);
    auto generator = [blank](Sequence<char>&, int) { return blank; };
    return std::shared_ptr<LazySequence<char>>(
        new LazySequence<char>(generator, std::move(prefix),
                               Cardinality::Infinite));
  }
  // Преобразовать абсолютный индекс в локальный
  int ToLocalIndex(int absolute_index) const {
    return absolute_index >= 0 ? absolute_index : -absolute_index - 1;
  }

  // Материализовать ленивую последовательность до нужного индекса
  LazySequence<char>* EnsureMaterialized(
      const std::shared_ptr<LazySequence<char>>& tape, int index) const {
    tape->Get(index);
    return tape.get();
  }

  // Читаем по абсолютному индексу, выбирая левую или правую часть
  char ReadAt(int absolute_index) const {
    auto& tape = absolute_index >= 0 ? right_tape_ : left_tape_;
    int local_index = ToLocalIndex(absolute_index);
    EnsureMaterialized(tape, local_index);
    return tape->Get(local_index);
  }

  // Пишем по абсолютному индексу
  void WriteAt(int absolute_index, char symbol) {
    auto& tape = absolute_index >= 0 ? right_tape_ : left_tape_;
    int local_index = ToLocalIndex(absolute_index);
    EnsureMaterialized(tape, local_index);
    if (tape->Get(local_index) == symbol) {
      return;
    }
    tape.reset(tape->Set(local_index, symbol));
  }

  // Записать начальную строку на ленту
  void LoadInput(const std::string& input) {
    for (size_t i = 0; i < input.size(); ++i) {
      WriteAt(static_cast<int>(i), input[i]);
    }
  }
};

// Класс МТ
class TuringMachine {
 public:
  // Конструктор
  TuringMachine(std::string start_state, TuringTape tape = TuringTape())
      : tape_(std::move(tape)), current_state_(std::move(start_state)) {}

  const std::string& CurrentState() const { return current_state_; }            // Получить текущее состояние
  int HeadPosition() const { return tape_.HeadPosition(); }                     // Получить позицию головки 
  std::string GetView(int radius) const { return tape_.GetView(radius); }       // Получить окно вокруг головки
  char Read() { return tape_.Read(); }                                          // Прочитать символ под головкой
  const TuringRule* NextRule() const { return FindRuleForCurrent(); }           // Найти правило для текущего состояния
  char Peek(int absolute_index) const { return tape_.Peek(absolute_index); }    // Посмотреть символ по индексу

  // Загружаем правила из потока
  void LoadRules(ReadOnlyStream<TuringRule>& stream) {
    while (true) {
      try {
        TuringRule rule = stream.Read();
        rules_[{rule.currentState, rule.readSymbol}] = rule;
      } catch (const SetException& e) {
        if (e.id == EndOfStream) {
          break;
        }
        throw;
      }
    }
  }

  // Один шаг: читаем правило, пишем символ, двигаемся, меняем состояние
  bool Step() {
    const TuringRule* rule = FindRuleForCurrent();
    if (rule == nullptr) {
      throw std::runtime_error("Нет перехода для этой пары состояние/символ");
    }

    tape_.Write(rule->writeSymbol);
    tape_.Move(rule->moveDirection);
    current_state_ = rule->newState;
    return current_state_ == "HALT";
  }

  // Запускает машину на заданное число шагов
  void Run(int max_steps, WriteOnlyStream<std::string>* logger = nullptr,
           int view_radius = 10) {
    for (int step = 0; step < max_steps; ++step) {
      if (logger != nullptr) {
        logger->Write(LogLine(step, view_radius));
      }
      if (current_state_ == "HALT") {
        break;
      }
      bool halted = Step();
      if (halted) {
        if (logger != nullptr) {
          logger->Write(LogLine(step + 1, view_radius));
        }
        break;
      }
    }
  }

 private:
  // Находим правило для текущего состояния и символа
  const TuringRule* FindRuleForCurrent() const {
    char current_symbol = tape_.Read();
    auto key = std::make_pair(current_state_, current_symbol);
    auto it = rules_.find(key);
    if (it == rules_.end()) {
      return nullptr;
    }
    return &it->second;
  }

  // Формируем строку для логов: шаг, состояние, позиция головы, окно ленты.
  std::string LogLine(int step, int view_radius) {
    std::ostringstream out;
    out << "шаг=" << step << " состояние=" << current_state_
        << " голова=" << tape_.HeadPosition()
        << " лента=" << tape_.GetView(view_radius);
    return out.str();
  }

  TuringTape tape_;                                             // лента машины
  std::string current_state_;                                   // текущее состояние            
  std::map<std::pair<std::string, char>, TuringRule> rules_;    // правила перехода         
};

#endif  
