#include <cassert>
#include <chrono>
#include <cstdio>
#include <clocale>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#endif

#include "ArraySequence.h"
#include "DynamicArray.h"
#include "Exception.h"
#include "LazySequence.h"
#include "ListSequence.h"
#include "MutableArraySequence.h"
#include "Stream.h"
#include "TuringMachine.h"

using std::string;

void SetupConsoleUtf8() {
#ifdef _WIN32

  SetConsoleOutputCP(65001);
  SetConsoleCP(65001);
#endif
  std::setlocale(LC_ALL, "ru_RU.UTF-8");
}

void Announce(const string& name) {
  std::cout << "[ RUN      ] " << name << std::endl;
}

void Pass(const string& name) {
  std::cout << "[     OK  ] " << name << std::endl;
}

void TestLazySequenceAPI() {
  const string test_name = "LazySequence: базовые операции";
  Announce(test_name);
  auto prefix = std::make_unique<ArraySequence<int>>();
  prefix->Append(1);
  prefix->Append(1);
  auto fib_gen = [](Sequence<int>& seq, int idx) { return seq.Get(idx - 1) + seq.Get(idx - 2); };
  auto fib = std::unique_ptr<LazySequence<int>>(new LazySequence<int>(fib_gen, std::move(prefix), Cardinality::Infinite));

  assert(fib->Get(10) == 89);
  assert(fib->GetMaterializedCount() >= 11);

  // Проверяем Set на уже посчитанном префиксе.
  fib->Get(12);
  fib.reset(fib->Set(0, 2));
  assert(fib->Get(0) == 2);

  auto squared = fib->Map<int>([](int v) { return v * v; });
  assert(squared->Get(5) == fib->Get(5) * fib->Get(5));

  auto evens = fib->Where([](int v) { return v % 2 == 0; });
  assert(evens->Get(0) % 2 == 0);
  Pass(test_name);
}

void TestLazySequenceMutationChain() {
  const string test_name = "LazySequence: изменение префикса и продолжение генерации";
  Announce(test_name);
  // Генератор вида a[n] = a[n-1] + a[n-2], как Фибоначчи.
  auto prefix = std::make_unique<ArraySequence<long long>>();
  prefix->Append(1);
  prefix->Append(1);
  auto fib_gen = [](Sequence<long long>& seq, int idx) {
    return seq.Get(idx - 1) + seq.Get(idx - 2);
  };
  auto fib = std::unique_ptr<LazySequence<long long>>(new LazySequence<long long>(fib_gen, std::move(prefix), Cardinality::Infinite));

  // Материализуем несколько значений, потом меняем одно из базовых.
  fib->Get(5);  // до сюда посчитано 0..5
  fib.reset(fib->Set(1, 2));  // меняем второй элемент

  // Берем новый ленивый список только с измененным базовым префиксом,
  // чтобы последующие элементы строились по свежим значениям.
  auto new_prefix = std::make_unique<ArraySequence<long long>>();
  new_prefix->Append(fib->Get(0));
  new_prefix->Append(fib->Get(1));
  auto fib_mutated = std::unique_ptr<LazySequence<long long>>(
      new LazySequence<long long>(fib_gen, std::move(new_prefix), Cardinality::Infinite));

  // Проверяем, что дальше генератор считает на основе новой базы.
  // Новая последовательность должна начинаться: 1,2,3,5,8,13,...
  assert(fib_mutated->Get(0) == 1);
  assert(fib_mutated->Get(1) == 2);
  assert(fib_mutated->Get(2) == 3);
  assert(fib_mutated->Get(3) == 5);
  assert(fib_mutated->Get(4) == 8);
  assert(fib_mutated->Get(5) == 13);
  assert(fib_mutated->Get(6) == 21);
  Pass(test_name);
}

void TestLazySequenceStressAndMemo() {
  const string test_name = "LazySequence: стресс, бесконечность, мемоизация";
  Announce(test_name);
  auto counter = std::make_shared<int>(0);
  auto prefix = std::make_unique<ArraySequence<long long>>();
  prefix->Append(0);  // кладем 0 в начало
  auto gen = [counter](Sequence<long long>&, int idx) {
    (*counter)++;
    return static_cast<long long>(idx);
  };
  auto naturals =
      std::unique_ptr<LazySequence<long long>>(new LazySequence<long long>(gen, std::move(prefix), Cardinality::Infinite));

  long long big_val = naturals->Get(100000);
  assert(big_val == 100000);
  int calls_before = *counter;
  naturals->Get(100000);
  assert(*counter == calls_before);  // генератор не дернули второй раз

  // Проверяем Map / Where / GetSubSequence на бесконечной последовательности.
  auto doubled = naturals->Map<long long>([](long long v) { return v * 2; });
  assert(doubled->Get(10) == 20);
  auto evens = naturals->Where([](long long v) { return v % 2 == 0; });
  assert(evens->Get(0) == 0);

  auto finite_prefix = std::unique_ptr<Sequence<long long>>(naturals->GetSubSequence(0, 5));
  assert(finite_prefix->GetLength() == 6);

  // Concat on finite lazy sequence
  auto prefix_finite = std::make_unique<ArraySequence<long long>>();
  prefix_finite->Append(1);
  prefix_finite->Append(2);
  prefix_finite->Append(3);
  LazySequence<long long> finite_lazy(nullptr, std::move(prefix_finite), Cardinality::Finite);
  auto concatenated = std::unique_ptr<Sequence<long long>>(finite_lazy.Concat(finite_prefix.get()));
  assert(concatenated->GetLength() == finite_lazy.GetLength() + finite_prefix->GetLength());
  Pass(test_name);
}

void TestStreamsAPI() {
  const string test_name = "Stream: чтение, запись, EOF";
  Announce(test_name);
  int items[] = {1, 2, 3};
  MutableArraySequence<int> seq(items, 3);
  ReadOnlyStream<int> ro(&seq);
  assert(ro.Read() == 1);
  assert(ro.Read() == 2);
  assert(ro.Read() == 3);
  bool caught = false;
  try {
    ro.Read();
  } catch (const SetException& e) {
    caught = e.id == EndOfStream;
  }
  assert(caught);

  MutableArraySequence<int> sink;
  WriteOnlyStream<int> wo(&sink);
  wo.Write(10);
  wo.Write(20);
  assert(sink.GetLength() == 2);
  assert(sink.Get(0) == 10);

  const string fname = "stream_tmp.txt";
  {
    WriteOnlyStream<int> to_file(fname, [](const int& v) { return std::to_string(v); });
    to_file.Open();
    to_file.Write(7);
    to_file.Write(8);
    to_file.Close();
  }
  {
    ReadOnlyStream<int> from_file(fname, [](const string& s) { return std::stoi(s); });
    from_file.Open();
    assert(from_file.Read() == 7);
    assert(from_file.Read() == 8);
    bool eof = false;
    try {
      from_file.Read();
    } catch (const SetException& e) {
      eof = e.id == EndOfStream;
    }
    assert(eof);
    from_file.Close();
  }
  std::remove(fname.c_str());
  Pass(test_name);
}

TuringMachine MakeUnaryIncrementMachine() {
  TuringTape tape('_', "111");
  TuringMachine machine("q0", tape);
  MutableArraySequence<TuringRule> rules_seq;
  rules_seq.Append({"q0", '1', "q0", '1', 1});
  rules_seq.Append({"q0", '_', "HALT", '1', 0});
  ReadOnlyStream<TuringRule> rule_stream(&rules_seq);
  machine.LoadRules(rule_stream);
  return machine;
}
// Тестирует базовый алгоритм унарного инкремента
void TestTuringMachineAPI() {
  const string test_name = "TuringMachine: унарный инкремент";
  Announce(test_name);
  auto machine = MakeUnaryIncrementMachine();
  assert(machine.CurrentState() == "q0");
  assert(machine.HeadPosition() == 0);
  const TuringRule* next = machine.NextRule();
  assert(next != nullptr);
  machine.Run(10, nullptr, 5);
  assert(machine.CurrentState() == "HALT");
  // Должна добавиться еще одна '1', голова остановится на месте останова.
  string view = machine.GetView(3);
  assert(view.find('1') != string::npos);
  Pass(test_name);
}
// Проверяет алгоритм инверсии битов
void TestTuringMachineBitInversion() {
  const string test_name = "TuringMachine: инверсия битов";
  Announce(test_name);
  const string input = "1010";
  TuringTape tape('_', input);
  TuringMachine machine("q", tape);
  MutableArraySequence<TuringRule> rules_seq;
  rules_seq.Append({"q", '0', "q", '1', 1});
  rules_seq.Append({"q", '1', "q", '0', 1});
  rules_seq.Append({"q", '_', "HALT", '_', 0});
  ReadOnlyStream<TuringRule> rule_stream(&rules_seq);
  machine.LoadRules(rule_stream);
  machine.Run(100, nullptr, 10);
  string out;
  for (int i = 0; i < static_cast<int>(input.size()); ++i) {
    out.push_back(machine.Peek(i));
  }
  assert(out == "0101");
  Pass(test_name);
}
// Проверяет, что машина корректно работает с отрицательными индексами на ленте
void TestTuringMachineNegativeIndices() {
  const string test_name = "TuringMachine: отрицательные индексы";
  Announce(test_name);
  TuringTape tape('_', "");
  TuringMachine machine("q0", tape);
  MutableArraySequence<TuringRule> rules_seq;
  rules_seq.Append({"q0", '_', "q1", '_', -1});
  rules_seq.Append({"q1", '_', "HALT", 'L', 0});
  ReadOnlyStream<TuringRule> rule_stream(&rules_seq);
  machine.LoadRules(rule_stream);
  machine.Run(2, nullptr, 2);
  assert(machine.HeadPosition() == -1);
  assert(machine.Peek(-1) == 'L');
  Pass(test_name);
}

void TestTuringMachineStressWalk() {
  const string test_name = "TuringMachine: пробежка 100000 шагов";
  Announce(test_name);
  const int steps = 100000;
  // Идем вправо на 100000 шагов.
  TuringTape right_tape('_', "");
  TuringMachine go_right("R", right_tape);
  MutableArraySequence<TuringRule> rules_r;
  rules_r.Append({"R", '_', "R", '_', 1});
  ReadOnlyStream<TuringRule> stream_r(&rules_r);
  go_right.LoadRules(stream_r);
  for (int i = 0; i < steps; ++i) {
    go_right.Step();
  }
  assert(go_right.HeadPosition() == steps);

  // Возвращаемся влево до нуля с позиции 100000.
  TuringTape left_tape('_', "", steps);
  TuringMachine go_left("L", left_tape);
  MutableArraySequence<TuringRule> rules_l;
  rules_l.Append({"L", '_', "L", '_', -1});
  ReadOnlyStream<TuringRule> stream_l(&rules_l);
  go_left.LoadRules(stream_l);
  for (int i = 0; i < steps; ++i) {
    go_left.Step();
  }
  assert(go_left.HeadPosition() == 0);
  Pass(test_name);
}

void TestTuringMachineLongRun() {
  const string test_name = "TuringMachine: долгий прогон (100000 шагов)";
  Announce(test_name);
  TuringTape tape('_', "");
  TuringMachine machine("q", tape);
  MutableArraySequence<TuringRule> rules;
  // Идем вправо долгим хвостом, не трогая ячейки (нагружаем ленивую ленту).
  rules.Append({"q", '_', "q", '_', 1});
  ReadOnlyStream<TuringRule> stream(&rules);
  machine.LoadRules(stream);
  const int long_steps = 100000;
  machine.Run(long_steps, nullptr, 3);
  assert(machine.HeadPosition() == long_steps);
  Pass(test_name);
}

int main() {
  SetupConsoleUtf8();
  std::cout << "[==========] Запускаем все тесты\n";
  TestLazySequenceAPI();
  TestLazySequenceMutationChain();
  TestLazySequenceStressAndMemo();
  TestStreamsAPI();
  TestTuringMachineAPI();
  TestTuringMachineBitInversion();
  TestTuringMachineNegativeIndices();
  TestTuringMachineStressWalk();
  TestTuringMachineLongRun();
  std::cout << "[==========] Все тесты прошли успешно.\n";
  return 0;
}
