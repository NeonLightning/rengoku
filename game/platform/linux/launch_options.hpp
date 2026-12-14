#pragma once
#include <cstdlib>
#include <cstring>
#include <map>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace rengoku_cli {
struct Options {
  bool help{};
  bool mute{};
  std::map<std::string,std::optional<std::string>> settings{
    {"RGL_FULLSCREEN",std::nullopt}, {"RGL_RENDER_SCALE","2"},
    {"RGL_SKIP_TUTORIAL_FMV","1"}, {"RGL_LOAD_STATE",std::nullopt},
    {"RGL_STATE_FILE",std::nullopt}, {"RGL_STATE_CONTROL",std::nullopt},
    {"RGL_DISC_ROOT",std::nullopt}, {"RGL_DISC_IMAGE",std::nullopt},
    {"RGL_WRITABLE_ROOT",std::nullopt}, {"RGL_TEXTURE_HASH","xxh3"},
    {"RGL_RENDER_LOG",std::nullopt}, {"RGL_GE_TIMING",std::nullopt},
    {"RGL_FRAME_TIMES",std::nullopt}, {"RGL_GAMEPAD_LOG",std::nullopt},
    {"RGL_VERBOSE","0"}
  };
  // Existing backends consume these settings internally. Command-line parsing
  // is the public interface; stale launch-script environment defaults are reset.
  void apply() const {
    for (const auto& [key, value] : settings)
      set_environment(key.c_str(), value ? value->c_str() : nullptr);
#ifdef _WIN32
    set_environment("RGL_MUTE", mute ? "1" : nullptr);
#else
    if (mute)
      set_environment("SDL_AUDIODRIVER", "dummy");
    else if (const auto* driver = std::getenv("SDL_AUDIODRIVER");
             driver && std::strcmp(driver, "dummy") == 0)
      set_environment("SDL_AUDIODRIVER", nullptr);
#endif
  }

private:
  static void set_environment(const char* key, const char* value) {
#ifdef _WIN32
    _putenv_s(key, value ? value : "");
#else
    if (value) ::setenv(key, value, 1);
    else ::unsetenv(key);
#endif
  }
};
inline Options parse(int argc,const char* const* argv) {
  Options result;
  const std::map<std::string,std::string> values{
    {"--scale","RGL_RENDER_SCALE"},{"--render-scale","RGL_RENDER_SCALE"},
    {"--load-state","RGL_LOAD_STATE"},{"--state-file","RGL_STATE_FILE"},
    {"--state-control","RGL_STATE_CONTROL"},{"--disc-root","RGL_DISC_ROOT"},
    {"--disc-image","RGL_DISC_IMAGE"},{"--writable-root","RGL_WRITABLE_ROOT"},
    {"--texture-hash","RGL_TEXTURE_HASH"},{"--frame-times","RGL_FRAME_TIMES"}
  };
  const std::map<std::string,std::string> enabled{
    {"--fullscreen","RGL_FULLSCREEN"},{"--skip-tutorial-fmv","RGL_SKIP_TUTORIAL_FMV"},
    {"--render-log","RGL_RENDER_LOG"},{"--ge-timing","RGL_GE_TIMING"},
    {"--gamepad-log","RGL_GAMEPAD_LOG"},{"--verbose","RGL_VERBOSE"}
  };
  for(int i=1;i<argc;++i) {
    std::string option=argv[i];
    const auto equal=option.find('=');
    std::optional<std::string> attached;
    if(equal!=std::string::npos){attached=option.substr(equal+1);option.resize(equal);}
    if(auto found=values.find(option);found!=values.end()) {
      std::string value;
      if(attached)value=*attached;
      else {
        if(i+1>=argc || std::string_view(argv[i+1]).starts_with("--"))
          throw std::runtime_error("missing value for "+option);
        value=argv[++i];
      }
      if(value.empty())throw std::runtime_error("empty value for "+option);
      if(found->second=="RGL_RENDER_SCALE" && value!="1" && value!="2")
        throw std::runtime_error("--scale must be 1 or 2");
      if(found->second=="RGL_TEXTURE_HASH" && value!="xxh3" && value!="fnv")
        throw std::runtime_error("--texture-hash must be xxh3 or fnv");
      result.settings[found->second]=std::move(value);
      continue;
    }
    if(attached)throw std::runtime_error(option+" does not accept a value");
    if(option=="--help" || option=="-h")result.help=true;
    else if(option=="--mute")result.mute=true;
    else if(option=="--audio")result.mute=false;
    else if(option=="--windowed")result.settings["RGL_FULLSCREEN"]=std::nullopt;
    else if(option=="--play-tutorial-fmv")result.settings["RGL_SKIP_TUTORIAL_FMV"]=std::nullopt;
    else if(option=="--quiet")result.settings["RGL_VERBOSE"]="0";
    else if(auto found=enabled.find(option);found!=enabled.end())result.settings[found->second]="1";
    else throw std::runtime_error("unknown option: "+option);
  }
  return result;
}
inline void usage(std::ostream& out) {
  out << R"(Usage: rengoku [options]

Playback and display:
  --mute                    Disable audio (audio is enabled by default)
  --audio                   Enable audio explicitly
  --fullscreen              Fullscreen; default is windowed
  --windowed                Windowed explicitly
  --scale 1|2               Rendering scale (default: 2; alias --render-scale)
  --skip-tutorial-fmv        Skip the post-name tutorial video (default)
  --play-tutorial-fmv        Play that tutorial video

Save states and files:
  --load-state FILE         Start directly from a playable save state
  --state-file FILE         F5/F8 file (default: states/slot1.rgs)
  --state-control DIR       Enable file-based automation requests
  --disc-root DIR           Extracted game files (default: auto-detected)
  --disc-image FILE         Original disc image (default: auto-detected)
  --writable-root DIR       PSP memory-stick files (default: ms0)

Diagnostics (off by default):
  --render-log              Log presentation FPS and rendering timings
  --ge-timing               Log graphics-command timings
  --frame-times FILE        Record frame-time CSV and stall diagnostics
  --gamepad-log             Log gamepad input
  --texture-hash xxh3|fnv   Texture validation hash (default: xxh3)
  --verbose | --quiet       Runtime logging (default: quiet)
  -h, --help                Show this help without starting the game
)";
}
} // namespace rengoku_cli
