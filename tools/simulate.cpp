#include "fan_control.h"
#include <iostream>
#include <sstream>
#include <string>

int main() {
  fan::Controller c;
  uint32_t time = fan::breakMs;
  std::cout << "BCA152  |  Smart Fan  |  Offline simulation\n"
            << "Type stop, low, normal, high, on, off or 0-100. Type q to quit.\n"
            << "No USB, Wi-Fi or Alexa connection. Starting at STOP.\n";
  std::string line;
  while (std::cout << "> " && std::getline(std::cin, line)) {
    if (line == "q" || line == "quit") break;
    if (line == "off" || line == "stop") c.power(false);
    else if (line == "on") c.power(true);
    else if (line == "low") c.request(33);
    else if (line == "normal") c.request(66);
    else if (line == "high") c.request(100);
    else {
      std::istringstream input(line);
      int value;
      char extra;
      if (!(input >> value) || value < 0 || value > 100 || (input >> extra)) {
        std::cout << "Use a whole number from 0 to 100 or a command listed above.\n";
        continue;
      }
      c.request(value);
    }
    c.tick(time);
    if (c.target() != c.applied()) {
      std::cout << "  All outputs off for " << fan::breakMs << " ms (simulated)\n";
      time += fan::breakMs;
      c.tick(time);
    }
    std::cout << "  " << fan::name(c.applied()) << "  " << c.applied() << "%   ";
    for (int i = 1; i <= 3; ++i)
      std::cout << " K" << i << (fan::channel(c.applied()) == i ? " [ON] " : " [--] ");
    std::cout << '\n';
    time += 1000;
  }
}
