#ifndef CONSOLE_VISUALIZER_H_
#define CONSOLE_VISUALIZER_H_

#include <chrono>
#include <iostream>
#include <string>
#include <thread>
#include <utility>
#include <sstream>

#include "TuringMachine.h"

class ConsoleVisualizer {
 public:
  ConsoleVisualizer(TuringMachine machine, int view_radius = 10,
                    std::chrono::milliseconds delay =
                        std::chrono::milliseconds(200),
                    bool manual_step = false, int max_steps = 200)
      : machine_(std::move(machine)),
        view_radius_(view_radius),
        delay_(delay),
        manual_step_(manual_step),
        max_steps_(max_steps) {}

  void Run() {
    for (int step = 0; step < max_steps_; ++step) {
      const TuringRule* rule = machine_.NextRule();
      RenderFrame(step, rule);

      if (machine_.CurrentState() == "HALT" || rule == nullptr) {
        break;
      }

      if (manual_step_) {
        std::cout << "Press Enter to step (q + Enter to quit)...";
        std::string line;
        std::getline(std::cin, line);
        if (!line.empty() && (line[0] == 'q' || line[0] == 'Q')) {
          break;
        }
      } else {
        std::this_thread::sleep_for(delay_);
      }

      try {
        bool halted = machine_.Step();
        if (halted) {
          RenderFrame(step + 1, machine_.NextRule());
          break;
        }
      } catch (const std::exception& e) {
        RenderFrame(step, rule, e.what());
        break;
      }
    }
  }

 private:
  void ClearScreen() const {
#ifdef _WIN32
    // На Windows чаще срабатывает cls.
    std::system("cls");
#else
    std::cout << "\x1B[2J\x1B[H";
#endif
  }

  std::string RuleToString(const TuringRule* rule) const {
    if (rule == nullptr) {
      return "none";
    }
    char move = 'S';
    if (rule->moveDirection < 0) move = 'L';
    else if (rule->moveDirection > 0) move = 'R';

    std::ostringstream out;
    out << "(" << rule->currentState << "," << rule->readSymbol << ") -> ("
        << rule->newState << "," << rule->writeSymbol << "," << move << ")";
    return out.str();
  }

  void RenderFrame(int step, const TuringRule* rule,
                   const std::string& error = "") const {
    ClearScreen();
    std::string view = machine_.GetView(view_radius_);

    std::cout << "=== Turing Machine Visualizer ===\n";
    std::cout << "Step: " << step << "\n";
    std::cout << "State: " << machine_.CurrentState()
              << " | Head: " << machine_.HeadPosition() << "\n";
    std::cout << "Rule: " << RuleToString(rule) << "\n\n";

    std::string prefix = "Tape: ";
    std::cout << prefix << view << "\n";
    std::cout << prefix << PointerLine(view) << "\n";

    if (!error.empty()) {
      std::cout << "\nError: " << error << "\n";
    }
    std::cout.flush();
  }

  std::string PointerLine(const std::string& view) const {
    size_t caret_pos = view.size() / 2;
    size_t bracket = view.find('[');
    if (bracket != std::string::npos && bracket + 1 < view.size()) {
      caret_pos = bracket + 1;
    }
    return std::string(caret_pos, ' ') + "^";
  }

  TuringMachine machine_;
  int view_radius_;
  std::chrono::milliseconds delay_;
  bool manual_step_;
  int max_steps_;
};

#endif  // CONSOLE_VISUALIZER_H_
