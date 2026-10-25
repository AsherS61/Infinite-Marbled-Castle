#include "utils/Stroke.h"

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>
#include <stdexcept>

std::vector<Stroke> loadStrokes(const std::string& path) {
  std::ifstream in(path);
  if (!in.is_open()) throw std::runtime_error("could not open stroke file " + path);

  std::vector<Stroke> strokes;
  std::string         line;
  for (int number = 1; std::getline(in, line); ++number) {
    std::size_t hash = line.find('#');
    if (hash != std::string::npos) line.erase(hash);
    if (line.find_first_not_of(" \t\r") == std::string::npos) continue;

    std::istringstream fields(line);
    Stroke             s{};
    if (!(fields >> s.surface >> s.brush >> s.a.x >> s.a.y >> s.b.x >> s.b.y >> s.r >> s.extra))
      throw std::runtime_error(path + ":" + std::to_string(number) +
                               ": want 'surface brush ax ay bx by r extra'");
    strokes.push_back(s);
  }
  return strokes;
}

void saveStrokes(const std::string& path, const std::vector<Stroke>& strokes) {
  std::filesystem::path parent = std::filesystem::path(path).parent_path();
  if (!parent.empty()) std::filesystem::create_directories(parent);
  std::ofstream out(path);
  if (!out.is_open()) throw std::runtime_error("could not write stroke file " + path);
  out << std::setprecision(std::numeric_limits<float>::max_digits10);

  out << "# surface brush ax ay bx by r extra   (tray metres; oldest first)\n";
  for (const Stroke& s : strokes)
    out << s.surface << ' ' << s.brush << ' ' << s.a.x << ' ' << s.a.y << ' ' << s.b.x << ' '
        << s.b.y << ' ' << s.r << ' ' << s.extra << '\n';
}
