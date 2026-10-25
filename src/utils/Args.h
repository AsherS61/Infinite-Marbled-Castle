#ifndef __ARGS_H_INCLUDED__
#define __ARGS_H_INCLUDED__

#include <cstdint>
#include <map>
#include <string>

struct Args {
  float         time      = 1.0f;
  bool          timeFixed = false;
  bool          headless  = false;
  std::string   save;
  std::uint32_t mode      = 0;
  std::uint32_t knob      = 0;
  bool          knobSet   = false;
  float         knobf     = 0.0f;
  bool          knobfSet  = false;
  std::uint32_t width     = 0;  // --size WxH; 0 keeps the program's default
  std::uint32_t height    = 0;

  std::map<std::string, std::string> options;
};

Args parseArgs(int argc, char** argv);

#endif
