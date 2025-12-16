#include <iostream>
#include <memory>
#include <string>
#include <vector>
#include <functional>
#include <map>
#include <sstream>
#include <chrono>
#include <thread>
#include <fstream>
#include <clocale>
#include <cstdlib>

#include "LazySequence.h"
#include "Exception.h"
#include "ArraySequence.h"
#include "Stream.h"
#include "MutableArraySequence.h"
#include "TuringMachine.h"
#include "ConsoleVisualizer.h"

struct ProgramConfig {
    std::string start_state;
    std::string tape_string;
    std::vector<TuringRule> rules;
};

void SetupConsoleUtf8Main() {
#ifdef _WIN32
    std::system("chcp 65001 > nul");
#endif
    std::setlocale(LC_ALL, "ru_RU.UTF-8");
}

// МТ унарный инкремент 
TuringMachine CreateUnaryIncrementMachine() {
    TuringTape tape('_', "111");
    TuringMachine machine("q0", tape);
    MutableArraySequence<TuringRule> rules_seq;
    rules_seq.Append({"q0", '1', "q0", '1', 1});    // Бежим вправо по единицам.
    rules_seq.Append({"q0", '_', "HALT", '1', 0});  // Дошли до пустой, записали 1 и стоп.

    ReadOnlyStream<TuringRule> rule_stream(&rules_seq);
    machine.LoadRules(rule_stream);
    return machine;
}
// Запуск МТ унарный инкремент 
void RunTuringMachineDemo() {
    std::cout << "\n--- Демонстрация машины Тьюринга (унарный инкремент) ---" << std::endl;

    auto machine = CreateUnaryIncrementMachine();

    MutableArraySequence<std::string> log_seq;
    WriteOnlyStream<std::string> logger(&log_seq);

    machine.Run(20, &logger, 6);

    for (int i = 0; i < log_seq.GetLength(); ++i) {
        std::cout << log_seq.Get(i) << std::endl;
    }
}
// Запуск демонстрации МТ унарный инкремент 
void RunVisualTuringMachineDemo() {
    std::cout << "\n--- Визуализация машины Тьюринга (унарный инкремент) ---" << std::endl;
    auto machine = CreateUnaryIncrementMachine();
    ConsoleVisualizer viz(std::move(machine), /*view_radius=*/10,
                          std::chrono::milliseconds(400),
                          /*manual_step=*/false,
                          /*max_steps=*/40);
    viz.Run();
}
// Запись переходов
bool ParseRuleLine(const std::string& line, TuringRule& out_rule) {
    std::string cleaned = line;
    if (cleaned.empty()) return false;
    if (cleaned[0] == '#') return false;
    for (size_t pos = cleaned.find("->"); pos != std::string::npos; pos = cleaned.find("->")) {
        cleaned.replace(pos, 2, " ");
    }
    std::stringstream ss(cleaned);
    std::string move_str;
    if (!(ss >> out_rule.currentState)) return false;
    std::string read_str;
    if (!(ss >> read_str) || read_str.size() != 1) return false;
    out_rule.readSymbol = read_str[0];
    if (!(ss >> out_rule.newState)) return false;
    std::string write_str;
    if (!(ss >> write_str) || write_str.size() != 1) return false;
    out_rule.writeSymbol = write_str[0];
    if (!(ss >> move_str)) return false;
    char m = move_str[0];
    if (m == 'L' || m == 'l') out_rule.moveDirection = -1;
    else if (m == 'R' || m == 'r') out_rule.moveDirection = 1;
    else out_rule.moveDirection = 0;
    return true;
}
// Ручной ввод программы МТ
ProgramConfig ReadProgramManual() {
    ProgramConfig cfg;
    std::cout << "Введите начальное состояние (например, q0): ";
    std::getline(std::cin, cfg.start_state);
    if (cfg.start_state.empty()) cfg.start_state = "q0";
    std::cout << "Введите начальную ленту (строка, например 111): ";
    std::getline(std::cin, cfg.tape_string);
    std::cout << "Вводите правила построчно (формат: q1 1 -> q2 0 R). Пустая строка завершит ввод.\n";
    while (true) {
        std::cout << "> ";
        std::string line;
        std::getline(std::cin, line);
        if (line.empty()) break;
        TuringRule rule{};
        if (!ParseRuleLine(line, rule)) {
            std::cout << "Не получилось распарсить правило, попробуйте еще раз.\n";
            continue;
        }
        cfg.rules.push_back(rule);
    }
    return cfg;
}
// Чтение МТ из файла
bool ReadProgramFromFile(const std::string& path, ProgramConfig& cfg) {
    std::ifstream file(path);
    if (!file.is_open()) {
        std::cerr << "Не удалось открыть файл: " << path << std::endl;
        return false;
    }
    std::string line;
    while (std::getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;
        if (cfg.start_state.empty()) {
            cfg.start_state = line;
            continue;
        }
        if (cfg.tape_string.empty()) {
            cfg.tape_string = line;
            continue;
        }
        TuringRule rule{};
        if (ParseRuleLine(line, rule)) {
            cfg.rules.push_back(rule);
        }
    }
    if (cfg.start_state.empty()) cfg.start_state = "q0";
    return !cfg.rules.empty();
}
// ЗАпускает МТ пользователя
void RunProgram(const ProgramConfig& cfg, int max_steps, int view_radius) {
    TuringTape tape('_', cfg.tape_string);
    TuringMachine machine(cfg.start_state, tape);
    MutableArraySequence<TuringRule> rule_seq;
    for (const auto& r : cfg.rules) {
        rule_seq.Append(r);
    }
    ReadOnlyStream<TuringRule> stream(&rule_seq);
    machine.LoadRules(stream);

    MutableArraySequence<std::string> log_seq;
    WriteOnlyStream<std::string> logger(&log_seq);
    machine.Run(max_steps, &logger, view_radius);

    std::cout << "Лог выполнения:\n";
    for (int i = 0; i < log_seq.GetLength(); ++i) {
        std::cout << log_seq.Get(i) << std::endl;
    }
}
// Запуск "анимации"
void RunProgramLiveView(const ProgramConfig& cfg, int max_steps, int view_radius, int delay_ms = 400) {
    TuringTape tape('_', cfg.tape_string);
    TuringMachine machine(cfg.start_state, tape);
    MutableArraySequence<TuringRule> rule_seq;
    for (const auto& r : cfg.rules) {
        rule_seq.Append(r);
    }
    ReadOnlyStream<TuringRule> stream(&rule_seq);
    machine.LoadRules(stream);

    auto clear = []() {
#ifdef _WIN32
        std::system("cls");
#else
        std::cout << "\x1B[2J\x1B[H";
#endif
    };

    for (int step = 0; step < max_steps; ++step) {
        clear();
        const TuringRule* rule = machine.NextRule();
        std::cout << "=== Turing Machine Live View ===\n";
        std::cout << "Шаг: " << step << "\n";
        std::cout << "Состояние: " << machine.CurrentState()
                  << " | Голова: " << machine.HeadPosition() << "\n";
        std::cout << "Правило: ";
        if (rule) {
            char move = rule->moveDirection < 0 ? 'L' : (rule->moveDirection > 0 ? 'R' : 'S');
            std::cout << "(" << rule->currentState << "," << rule->readSymbol << ") -> ("
                      << rule->newState << "," << rule->writeSymbol << "," << move << ")";
        } else {
            std::cout << "нет";
        }
        std::cout << "\n\n";
        std::string view = machine.GetView(view_radius);
        std::string prefix = "Лента: ";
        std::cout << prefix << view << "\n";
        std::cout << prefix << std::string(view.find('[') + 1, ' ') << "^\n";

        if (machine.CurrentState() == "HALT" || rule == nullptr) {
            break;
        }

        bool halted = false;
        try {
            halted = machine.Step();
        } catch (const std::exception& e) {
            std::cout << "\nОшибка: " << e.what() << "\n";
            break;
        }
        if (halted) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(delay_ms));
    }
}
// Меню
void ShowInteractiveMenu() {
    while (true) {
        std::cout << "\n--- Меню ---\n";
        std::cout << "1) Запустить готовую демонстрацию (унарный инкремент)\n";
        std::cout << "2) Ввести программу машины Тьюринга вручную\n";
        std::cout << "3) Загрузить программу машины Тьюринга из файла\n";
        std::cout << "4) Live View (очистка экрана на каждом шаге) для готовой демонстрации\n";
        std::cout << "0) Выход\n";
        std::cout << "Ваш выбор: ";
        std::string choice;
        std::getline(std::cin, choice);
        if (choice == "0") break;
        if (choice == "1") {
            RunTuringMachineDemo();
        } else if (choice == "2") {
            ProgramConfig cfg = ReadProgramManual();
            int steps = 200;
            std::cout << "Сколько шагов выполнить? (по умолчанию 200): ";
            std::string steps_str;
            std::getline(std::cin, steps_str);
            if (!steps_str.empty()) {
                try {
                    steps = std::stoi(steps_str);
                } catch (...) {
                    std::cout << "Не удалось понять число, берем 200.\n";
                    steps = 200;
                }
            }
            std::cout << "Включить Live View? (y/N): ";
            std::string lv;
            std::getline(std::cin, lv);
            bool live = !lv.empty() && (lv[0] == 'y' || lv[0] == 'Y');
            if (live) {
                RunProgramLiveView(cfg, steps, 10);
            } else {
                RunProgram(cfg, steps, 10);
            }
        } else if (choice == "3") {
            std::cout << "Укажите путь к файлу с программой: ";
            std::string path;
            std::getline(std::cin, path);
            ProgramConfig cfg;
            if (ReadProgramFromFile(path, cfg)) {
                std::cout << "Включить Live View? (y/N): ";
                std::string lv;
                std::getline(std::cin, lv);
                bool live = !lv.empty() && (lv[0] == 'y' || lv[0] == 'Y');
                if (live) {
                    RunProgramLiveView(cfg, 200, 10);
                } else {
                    RunProgram(cfg, 200, 10);
                }
            } else {
                std::cout << "Не удалось загрузить программу из файла.\n";
            }
        } else if (choice == "4") {
            auto machine = CreateUnaryIncrementMachine();
            ConsoleVisualizer viz(std::move(machine), /*view_radius=*/10,
                                  std::chrono::milliseconds(400),
                                  /*manual_step=*/false,
                                  /*max_steps=*/40);
            viz.Run();
        } else {
            std::cout << "Неизвестный пункт. Попробуйте еще раз.\n";
        }
    }
}

int main() {
    try {
        SetupConsoleUtf8Main();
        std::cout << "Добро пожаловать в визуализатор машины Тьюринга.\n";
        std::cout << "Здесь можно:\n"
                     " - посмотреть готовую демонстрацию;\n"
                     " - ввести правила вручную;\n"
                     " - загрузить правила из файла.\n";
        ShowInteractiveMenu();
    } catch (const SetException& e) { 
        std::cerr << "Тест рухнул с исключением SetException: " << e.what() << std::endl;
        return 1;
    } catch (const std::exception& e) {
        std::cerr << "Поймали стандартное исключение: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}
