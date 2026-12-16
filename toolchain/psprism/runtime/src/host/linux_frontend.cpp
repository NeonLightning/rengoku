#include <rengoku_runtime/cheats.hpp>
#include "ge/ge_cache.hpp"
#include "ge/ge_framebuffer_source.hpp"
#include "host.hpp"
#include <rengoku_runtime/runtime.hpp>

#include <SDL2/SDL.h>
#include <SDL2/SDL_opengl.h>
#include <SDL2/SDL_opengl_glext.h>

#include <algorithm>
#include <chrono>
#include <ctime>
#include <cctype>
#include <cstring>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cerrno>
#include <filesystem>
#include <fstream>
#ifdef __linux__
#include <fcntl.h>
#include <linux/joystick.h>
#include <unistd.h>
#endif
#include <memory>
#include <mutex>
#include <unordered_map>
#include <utility>
#include <vector>

namespace refract { bool pause_for_terminal(bool); }
namespace refract::host {
std::atomic<int>& playback_volume();
namespace {
struct Batch {
  std::uint32_t type{};
  std::vector<GeometryVertex> vertices;
  std::shared_ptr<const std::vector<std::uint8_t>> texture;
  std::uint32_t texture_width{}, texture_height{};
  GeometryState state;
};
struct CpuFrame {
  std::vector<std::uint8_t> pixels;
  std::uint32_t width{}, height{}, address{};
};
struct RenderTarget {
  GLuint framebuffer{}, color{}, depth{};
  std::uint32_t width{}, height{}, stride{}, format{};
};
struct CachedTexture {
  GLuint id{};
  std::uint32_t width{}, height{};
  std::uint64_t content_hash{};
};

SDL_Window *window{};
SDL_Window *presentation_window{};
Uint64 checkpoint_status_until{};
SDL_Renderer *presentation_renderer{};
SDL_Texture *presentation_texture{};
std::uint32_t presentation_texture_width{}, presentation_texture_height{};
SDL_GLContext context{};
PFNGLBLENDCOLORPROC blend_color{};
PFNGLBLENDEQUATIONPROC blend_equation{};
std::mutex batch_mutex;
std::vector<Batch> building, pending;
std::vector<Batch> presented;
std::mutex cpu_mutex;
std::unordered_map<std::uint32_t, CpuFrame> cpu_frames;
ge::FramebufferSourceTracker framebuffer_sources;
std::atomic_uint64_t display_serial{};
std::atomic_uint32_t display_framebuffer_address{0x04000000U};
std::unordered_map<std::uint64_t, CachedTexture> texture_cache;
std::unordered_map<std::uint32_t, RenderTarget> render_targets;
PFNGLGENFRAMEBUFFERSPROC gen_framebuffers{};
PFNGLDELETEFRAMEBUFFERSPROC delete_framebuffers{};
PFNGLBINDFRAMEBUFFERPROC bind_framebuffer{};
PFNGLFRAMEBUFFERTEXTURE2DPROC framebuffer_texture_2d{};
PFNGLCHECKFRAMEBUFFERSTATUSPROC check_framebuffer_status{};
PFNGLGENRENDERBUFFERSPROC gen_renderbuffers{};
PFNGLDELETERENDERBUFFERSPROC delete_renderbuffers{};
PFNGLBINDRENDERBUFFERPROC bind_renderbuffer{};
PFNGLRENDERBUFFERSTORAGEPROC renderbuffer_storage{};
PFNGLFRAMEBUFFERRENDERBUFFERPROC framebuffer_renderbuffer{};
std::atomic_uint32_t buttons{}, controller_buttons{}, latched{}, analog_directions{};
std::atomic_int controller_x{}, controller_y{};
SDL_GameController *game_controller{};
SDL_JoystickID controller_id{-1};
#ifdef __linux__
int raw_dpad_fd{-1};
int raw_dpad_x{}, raw_dpad_y{};
std::array<Uint32, 4> raw_dpad_until{};
#endif
std::atomic_uint32_t raw_dpad_latched{};
std::atomic_bool verbose{}, exit_requested{}, dirty{};
std::optional<DialogResult> completed_dialog;
std::mutex dialog_mutex;
ge::CacheMetricsAccumulator cache_metrics;

constexpr std::uint32_t psp_select = 0x000001U, psp_start = 0x000008U;
constexpr std::uint32_t psp_up = 0x000010U, psp_right = 0x000020U;
constexpr std::uint32_t psp_down = 0x000040U, psp_left = 0x000080U;
constexpr std::uint32_t psp_l = 0x000100U, psp_r = 0x000200U;
constexpr std::uint32_t psp_triangle = 0x001000U, psp_circle = 0x002000U;
constexpr std::uint32_t psp_cross = 0x004000U, psp_square = 0x008000U;
constexpr std::uint32_t analog_left = 1U, analog_right = 2U, analog_up = 4U,
                        analog_down = 8U;

#ifdef __linux__
void open_raw_dpad() {
  if (raw_dpad_fd >= 0) return;
  for (int index = 0; index < 16; ++index) {
    const auto name_path = "/sys/class/input/js" + std::to_string(index) +
                           "/device/name";
    std::ifstream name_file(name_path);
    std::string name;
    std::getline(name_file, name);
    if (name.find("8BitDo Pro 2") == std::string::npos) continue;
    const auto device = "/dev/input/js" + std::to_string(index);
    raw_dpad_fd = open(device.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (raw_dpad_fd >= 0) {
      std::fprintf(stderr, "[psprism:opengl] raw D-pad device: %s\n",
                   device.c_str());
      break;
    }
  }
}
void poll_raw_dpad() {
  if (raw_dpad_fd < 0) return;
  js_event event{};
  while (read(raw_dpad_fd, &event, sizeof(event)) == sizeof(event)) {
    if ((event.type & ~JS_EVENT_INIT) != JS_EVENT_AXIS) continue;
    if (event.number == 6) {
      raw_dpad_x = event.value;
      if (event.value < -16000) { raw_dpad_latched.fetch_or(psp_left); raw_dpad_until[3] = SDL_GetTicks() + 90U; }
      if (event.value > 16000) { raw_dpad_latched.fetch_or(psp_right); raw_dpad_until[1] = SDL_GetTicks() + 90U; }
    }
    if (event.number == 7) {
      raw_dpad_y = event.value;
      if (event.value < -16000) { raw_dpad_latched.fetch_or(psp_up); raw_dpad_until[0] = SDL_GetTicks() + 90U; }
      if (event.value > 16000) { raw_dpad_latched.fetch_or(psp_down); raw_dpad_until[2] = SDL_GetTicks() + 90U; }
    }
    if (std::getenv("RGL_GAMEPAD_LOG") != nullptr &&
        (event.number == 6 || event.number == 7))
      std::fprintf(stderr, "[psprism:raw-pad] axis=%u value=%d type=%u\n",
                   event.number, event.value, event.type);
  }
}

#endif

void update(std::atomic_uint32_t &value, std::uint32_t mask, bool pressed) {
  if (pressed)
    value.fetch_or(mask, std::memory_order_relaxed);
  else
    value.fetch_and(~mask, std::memory_order_relaxed);
}
void key(SDL_Keycode key, bool pressed) {
  std::uint32_t mask{};
  switch (key) {
  case SDLK_UP:
    mask = psp_up;
    break;
  case SDLK_RIGHT:
    mask = psp_right;
    break;
  case SDLK_DOWN:
    mask = psp_down;
    break;
  case SDLK_LEFT:
    mask = psp_left;
    break;
  case SDLK_q:
    mask = psp_l;
    break;
  case SDLK_e:
    mask = psp_r;
    break;
  case SDLK_i:
    mask = psp_triangle;
    break;
  case SDLK_l:
    mask = psp_circle;
    break;
  case SDLK_k:
    mask = psp_cross;
    break;
  case SDLK_j:
    mask = psp_square;
    break;
  case SDLK_RETURN:
    mask = psp_start;
    break;
  case SDLK_RSHIFT:
    mask = psp_select;
    break;
  case SDLK_a:
    update(analog_directions, analog_left, pressed);
    return;
  case SDLK_d:
    update(analog_directions, analog_right, pressed);
    return;
  case SDLK_w:
    update(analog_directions, analog_up, pressed);
    return;
  case SDLK_s:
    update(analog_directions, analog_down, pressed);
    return;
  default:
    return;
  }
  update(buttons, mask, pressed);
  if (pressed)
    latched.fetch_or(mask, std::memory_order_relaxed);
}

std::uint8_t expand4(std::uint32_t v) {
  return static_cast<std::uint8_t>((v << 4U) | v);
}
std::uint8_t expand5(std::uint32_t v) {
  return static_cast<std::uint8_t>((v << 3U) | (v >> 2U));
}
std::vector<std::uint8_t>
convert_frame(const std::uint8_t *src, std::uint32_t stride,
              std::uint32_t width, std::uint32_t height, std::uint32_t format) {
  const auto bpp = format == 3U ? 4U : 2U;
  std::vector<std::uint8_t> out(static_cast<std::size_t>(width) * height * 4U);
  for (std::uint32_t y = 0; y < height; ++y)
    for (std::uint32_t x = 0; x < width; ++x) {
      const auto si = (static_cast<std::size_t>(y) * stride + x) * bpp;
      const auto di = (static_cast<std::size_t>(y) * width + x) * 4U;
      std::uint8_t r{}, g{}, b{}, a = 255;
      if (format == 3U) {
        r = src[si];
        g = src[si + 1];
        b = src[si + 2];
        a = src[si + 3];
      } else {
        const auto p =
            static_cast<std::uint16_t>(src[si] | (src[si + 1] << 8U));
        if (format == 0U) {
          r = expand5(p & 31U);
          g = static_cast<std::uint8_t>(((p >> 5U) & 63U) * 255U / 63U);
          b = expand5((p >> 11U) & 31U);
        } else if (format == 1U) {
          r = expand5(p & 31U);
          g = expand5((p >> 5U) & 31U);
          b = expand5((p >> 10U) & 31U);
          a = (p & 0x8000U) ? 255 : 0;
        } else {
          r = expand4(p & 15U);
          g = expand4((p >> 4U) & 15U);
          b = expand4((p >> 8U) & 15U);
          a = expand4((p >> 12U) & 15U);
        }
      }
      out[di] = r;
      out[di + 1] = g;
      out[di + 2] = b;
      out[di + 3] = a;
    }
  return out;
}

GLuint
upload_texture(const std::shared_ptr<const std::vector<std::uint8_t>> &pixels,
               std::uint32_t width, std::uint32_t height,
               std::uint32_t address, std::uint64_t content_hash) {
  const auto required = static_cast<std::size_t>(width) * height * 4U;
  if (!pixels || width == 0U || height == 0U || pixels->size() < required)
    return 0;
  const auto key = static_cast<std::uint64_t>(address) |
                   (static_cast<std::uint64_t>(width) << 32U) |
                   (static_cast<std::uint64_t>(height) << 48U);
  auto found = texture_cache.find(key);
  if (found != texture_cache.end() &&
      found->second.content_hash == content_hash) {
    cache_metrics.record_texture(true, required);
    return found->second.id;
  }
  if (found == texture_cache.end() && texture_cache.size() >= 2048U) {
    for (const auto &[unused, cached] : texture_cache)
      glDeleteTextures(1, &cached.id);
    texture_cache.clear();
    found = texture_cache.end();
  }
  GLuint id{};
  if (found != texture_cache.end()) {
    id = found->second.id;
  } else {
    glGenTextures(1, &id);
  }
  glBindTexture(GL_TEXTURE_2D, id);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  if (found != texture_cache.end()) {
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, static_cast<GLsizei>(width),
                    static_cast<GLsizei>(height), GL_RGBA, GL_UNSIGNED_BYTE,
                    pixels->data());
    found->second.content_hash = content_hash;
  } else {
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, static_cast<GLsizei>(width),
                 static_cast<GLsizei>(height), 0, GL_RGBA, GL_UNSIGNED_BYTE,
                 pixels->data());
    texture_cache.emplace(key, CachedTexture{id, width, height, content_hash});
  }
  cache_metrics.record_texture(false, required);
  return id;
}

std::filesystem::path pending_preview;

void save_preview(const CpuFrame &frame) {
  auto file = std::exchange(pending_preview, {});
  using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)>;
  Surface source(SDL_CreateRGBSurfaceWithFormatFrom(
                     const_cast<std::uint8_t *>(frame.pixels.data()), frame.width,
                     frame.height, 32, frame.width * 4, SDL_PIXELFORMAT_RGBA32),
                 SDL_FreeSurface);
  Surface thumbnail(SDL_CreateRGBSurfaceWithFormat(0, 240, 136, 24,
                                                   SDL_PIXELFORMAT_RGB24),
                    SDL_FreeSurface);
  if (!source || !thumbnail ||
      SDL_BlitScaled(source.get(), nullptr, thumbnail.get(), nullptr) != 0)
    return;
  auto temp = file;
  temp += ".tmp";
  auto utf8 = temp.u8string();
  std::error_code error;
  if (SDL_SaveBMP(thumbnail.get(), reinterpret_cast<const char *>(utf8.c_str())) == 0)
    std::filesystem::rename(temp, file, error);
  std::filesystem::remove(temp, error);
}

bool quicksave(const std::filesystem::path &path, bool rotate) {
  namespace fs = std::filesystem;
  auto preview = path;
  preview += ".bmp";
  const auto history = path.parent_path() / "quicksaves";
  const auto backup = history / "previous.tmp";
  std::error_code error;
  try {
    const bool preserve = rotate && fs::is_regular_file(path);
    if (preserve) {
      fs::create_directories(history);
      fs::remove(backup);
      // The checkpoint writer atomically replaces the file on success.
      fs::create_hard_link(path, backup, error);
      if (error) {
        fs::copy_file(path, backup);
        fs::last_write_time(backup, fs::last_write_time(path));
      }
    }
    if (!Runtime::instance().save_checkpoint(path)) {
      if (preserve)
        fs::remove(backup, error);
      return false;
    }
    pending_preview = preview;
    if (preserve) {
      const auto previous = history / "previous.rgs";
      const auto older = history / "older.rgs";
      if (fs::exists(previous)) {
        fs::rename(previous, older);
        fs::remove(history / "older.rgs.bmp", error);
        fs::rename(history / "previous.rgs.bmp", history / "older.rgs.bmp", error);
      }
      fs::rename(backup, previous);
      fs::remove(history / "previous.rgs.bmp", error);
      fs::rename(preview, history / "previous.rgs.bmp", error);
    }
    fs::remove(preview, error);
    return true;
  } catch (const fs::filesystem_error &e) {
    std::fprintf(stderr, "[savestate] quicksave history: %s\n", e.what());
    checkpoint_notification("Quicksave history error");
    return false;
  }
}

Uint64 revert_at{};
unsigned preview_scale{};

void draw_scale_prompt() {
  const auto now = SDL_GetTicks64();
  if (now >= revert_at)
    return;
  // Five-column bitmap glyphs keep the prompt available in fullscreen
  // without loading a font library or touching the guest framebuffer.
  static constexpr std::string_view letters = "0123456789ACEKLNRSTVXB/";
  static constexpr Uint8 glyphs[][5] = {
      {62,81,73,69,62}, {0,66,127,64,0}, {98,81,73,73,70},
      {34,65,73,73,54}, {24,20,18,127,16}, {39,69,69,69,57},
      {60,74,73,73,48}, {1,113,9,5,3}, {54,73,73,73,54},
      {6,73,73,41,30}, {126,17,17,17,126}, {62,65,65,65,34},
      {127,73,73,73,65}, {127,8,20,34,65}, {127,64,64,64,64},
      {127,2,4,8,127}, {127,9,25,41,70}, {38,73,73,73,50},
      {1,1,127,1,1}, {31,32,64,32,31}, {99,20,8,20,99},{127,73,73,73,54},{32,16,8,4,2}};
  const auto seconds = (revert_at - now + 999) / 1000;
  const auto message = std::to_string(preview_scale) + "X  " +
      std::to_string(480 * preview_scale) + "X" + std::to_string(272 * preview_scale) +
      "   ENTER/A SAVE   ESC/B CANCEL   " + std::to_string(seconds) + "S";
  int width, height;
  SDL_RenderGetLogicalSize(presentation_renderer, &width, &height);
  const bool stretch = width == 0;
  if (stretch) {
    // Keep text proportional even when the game fills a wide window.
    SDL_GetRendererOutputSize(presentation_renderer, &width, &height);
    const int zoom = std::max(1, std::min(width / 480, height / 272));
    SDL_RenderSetScale(presentation_renderer, zoom, zoom);
    width /= zoom;
  }
  int x = width / 2 - static_cast<int>(message.size()) * 3;
  const SDL_Rect box{x - 8, 16, static_cast<int>(message.size()) * 6 + 16, 21};
  SDL_SetRenderDrawColor(presentation_renderer, 22, 24, 24, 255);
  SDL_RenderFillRect(presentation_renderer, &box);
  SDL_SetRenderDrawColor(presentation_renderer, 251, 143, 110, 255);
  SDL_RenderDrawRect(presentation_renderer, &box);
  SDL_SetRenderDrawColor(presentation_renderer, 250, 245, 233, 255);
  for (char ch : message) {
    const auto index = letters.find(ch);
    if (index != std::string_view::npos) {
      for (int col = 0; col < 5; ++col)
        for (int row = 0; row < 7; ++row)
          if (glyphs[index][col] & (1 << row))
            SDL_RenderDrawPoint(presentation_renderer, x + col, 23 + row);
    }
    x += 6;
  }
  SDL_SetRenderDrawColor(presentation_renderer, 0, 0, 0, 255);
  if (stretch)
    SDL_RenderSetScale(presentation_renderer, 1, 1);
}

void present_software_frame(const CpuFrame &frame) {
  if (!presentation_renderer || frame.pixels.empty() || !frame.width ||
      !frame.height)
    return;
  if (!pending_preview.empty())
    save_preview(frame);
  if (!presentation_texture ||
      presentation_texture_width != frame.width ||
      presentation_texture_height != frame.height) {
    if (presentation_texture)
      SDL_DestroyTexture(presentation_texture);
    presentation_texture = SDL_CreateTexture(
        presentation_renderer, SDL_PIXELFORMAT_RGBA32,
        SDL_TEXTUREACCESS_STREAMING, static_cast<int>(frame.width),
        static_cast<int>(frame.height));
    presentation_texture_width = frame.width;
    presentation_texture_height = frame.height;
    if (!presentation_texture) {
      std::fprintf(stderr, "[psprism:opengl] presentation texture: %s\n",
                   SDL_GetError());
      return;
    }
  }
  if (SDL_UpdateTexture(presentation_texture, nullptr, frame.pixels.data(),
                        static_cast<int>(frame.width * 4U)) != 0 ||
      SDL_RenderClear(presentation_renderer) != 0 ||
      SDL_RenderCopy(presentation_renderer, presentation_texture, nullptr,
                     nullptr) != 0)
    std::fprintf(stderr, "[psprism:opengl] render software frame: %s\n",
                 SDL_GetError());
  if (revert_at) draw_scale_prompt();
  SDL_RenderPresent(presentation_renderer);
}

std::uint32_t normalize_target(std::uint32_t address) {
  if (address < 0x00200000U || (address & 0x0fe00000U) == 0x04000000U)
    return 0x04000000U | (address & 0x001fffffU);
  return address;
}
// Geometry and framebuffer addresses stay in PSP units. Only GL storage,
// rasterization and the displayed readback use the higher pixel density.
struct DisplaySettings {
  unsigned scale = 2;
  std::string mode = "fit";
};
DisplaySettings display;

bool save_preference(const std::string &file, const std::string &value) {
  const auto temporary = file + "." + std::to_string(SDL_GetPerformanceCounter()) + ".tmp";
  std::ofstream output(temporary, std::ios::trunc);
  output << value << '\n';
  output.close();
  std::error_code error;
  if (output)
    std::filesystem::rename(temporary, file, error);
  if (output && !error)
    return true;
  std::filesystem::remove(temporary, error);
  checkpoint_notification("Could not save display setting");
  return false;
}

unsigned render_scale() { return display.scale; }

void clear_render_targets() {
  for (auto &[address, target] : render_targets) {
    if (delete_framebuffers)
      delete_framebuffers(1, &target.framebuffer);
    glDeleteTextures(1, &target.color);
    if (delete_renderbuffers)
      delete_renderbuffers(1, &target.depth);
  }
  render_targets.clear();
}

void apply_display(DisplaySettings next) {
  if (next.scale != display.scale) {
    SDL_GL_MakeCurrent(window, context);
    clear_render_targets();
  }
  display = next;
  const bool stretch = next.mode == "stretch";
  SDL_RenderSetIntegerScale(presentation_renderer, next.mode == "integer" ? SDL_TRUE : SDL_FALSE);
  SDL_RenderSetLogicalSize(presentation_renderer, stretch ? 0 : 480, stretch ? 0 : 272);
  dirty = true;
  std::fprintf(stderr, "[display] render=%ux%u scaling=%s\n",
               480 * display.scale, 272 * display.scale,
               display.mode.c_str());
}

RenderTarget *target_for(std::uint32_t address, std::uint32_t width,
                         std::uint32_t height, std::uint32_t stride,
                         std::uint32_t format) {
  if (!bind_framebuffer || !gen_framebuffers || !framebuffer_texture_2d ||
      !gen_renderbuffers || !bind_renderbuffer || !renderbuffer_storage ||
      !framebuffer_renderbuffer)
    return nullptr;
  auto &target = render_targets[normalize_target(address)];
  target.stride = stride;
  target.format = format;
  if (target.framebuffer && target.width >= width && target.height >= height)
    return &target;
  if (target.framebuffer) {
    if (delete_framebuffers)
      delete_framebuffers(1, &target.framebuffer);
    glDeleteTextures(1, &target.color);
    if (delete_renderbuffers)
      delete_renderbuffers(1, &target.depth);
  }
  target.width = std::max(width, target.width);
  target.height = std::max(height, target.height);
  if (!target.width || !target.height)
    return nullptr;
  glGenTextures(1, &target.color);
  glBindTexture(GL_TEXTURE_2D, target.color);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, target.width * render_scale(), target.height * render_scale(), 0,
               GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
  gen_framebuffers(1, &target.framebuffer);
  bind_framebuffer(GL_FRAMEBUFFER, target.framebuffer);
  framebuffer_texture_2d(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                         target.color, 0);
  gen_renderbuffers(1, &target.depth);
  bind_renderbuffer(GL_RENDERBUFFER, target.depth);
  renderbuffer_storage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, target.width * render_scale(),
                       target.height * render_scale());
  framebuffer_renderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER,
                           target.depth);
  framebuffer_renderbuffer(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT,
                           GL_RENDERBUFFER, target.depth);
  const bool complete =
      !check_framebuffer_status ||
      check_framebuffer_status(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
  bind_framebuffer(GL_FRAMEBUFFER, 0);
  if (!complete)
    return nullptr;
  return &target;
}
void draw_batch(const Batch &batch) {
  const auto &s = batch.state;
  static const GLenum comparisons[] = {
      GL_NEVER, GL_ALWAYS, GL_EQUAL, GL_NOTEQUAL,
      GL_LESS, GL_LEQUAL, GL_GREATER, GL_GEQUAL};
  if (s.depth_test || s.depth_write) {
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(s.depth_test
                    ? comparisons[std::min(s.depth_function, 7U)]
                    : GL_ALWAYS);
  } else {
    glDisable(GL_DEPTH_TEST);
  }
  glDepthMask(s.depth_write ? GL_TRUE : GL_FALSE);
  if (s.alpha_blend) {
    glEnable(GL_BLEND);
    const GLenum factors[] = {GL_DST_COLOR, GL_ONE_MINUS_DST_COLOR,
                              GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA,
                              GL_DST_ALPHA, GL_ONE_MINUS_DST_ALPHA,
                              GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA,
                              GL_DST_ALPHA, GL_ONE_MINUS_DST_ALPHA};
    const GLenum src =
        s.blend_source >= 10U
            ? GL_CONSTANT_COLOR
            : (s.blend_source < 10U ? factors[s.blend_source] : GL_ONE);
    const GLenum dst =
        s.blend_destination >= 10U
            ? GL_CONSTANT_COLOR
            : (s.blend_destination < 10U ? factors[s.blend_destination]
                                         : GL_ZERO);
    const auto fixed = s.blend_source >= 10U ? s.blend_fix_a : s.blend_fix_b;
    blend_color((fixed & 255U) / 255.0F, ((fixed >> 8U) & 255U) / 255.0F,
                 ((fixed >> 16U) & 255U) / 255.0F, 1.0F);
    glBlendFunc(src, dst);
    switch (s.blend_equation) {
    case 1:
      blend_equation(GL_FUNC_SUBTRACT);
      break;
    case 2:
      blend_equation(GL_FUNC_REVERSE_SUBTRACT);
      break;
    case 3:
      blend_equation(GL_MIN);
      break;
    case 4:
      blend_equation(GL_MAX);
      break;
    default:
      blend_equation(GL_FUNC_ADD);
      break;
    }
  } else
    glDisable(GL_BLEND);
  if (s.alpha_test) {
    static const GLenum compare[] = {GL_NEVER,    GL_ALWAYS, GL_EQUAL,
                                     GL_NOTEQUAL, GL_LESS,   GL_LEQUAL,
                                     GL_GREATER,  GL_GEQUAL};
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(s.alpha_function < 8U ? compare[s.alpha_function] : GL_ALWAYS,
                (s.alpha_reference & s.alpha_mask) / 255.0F);
  } else
    glDisable(GL_ALPHA_TEST);
  if (s.stencil_test) {
    static const GLenum compare[] = {GL_NEVER,    GL_ALWAYS, GL_EQUAL,
                                     GL_NOTEQUAL, GL_LESS,   GL_LEQUAL,
                                     GL_GREATER,  GL_GEQUAL};
    glEnable(GL_STENCIL_TEST);
    glStencilFunc(s.stencil_function < 8U ? compare[s.stencil_function]
                                          : GL_ALWAYS,
                  s.stencil_reference, s.stencil_read_mask);
    glStencilMask(s.stencil_write_mask);
    static const GLenum ops[] = {GL_KEEP, GL_ZERO, GL_REPLACE, GL_INVERT,
                                 GL_INCR, GL_DECR, GL_KEEP,    GL_KEEP};
    glStencilOp(s.stencil_fail < 8U ? ops[s.stencil_fail] : GL_KEEP,
                s.stencil_depth_fail < 8U ? ops[s.stencil_depth_fail] : GL_KEEP,
                s.stencil_depth_pass < 8U ? ops[s.stencil_depth_pass]
                                          : GL_KEEP);
  } else
    glDisable(GL_STENCIL_TEST);
  glColorMask((s.color_write_mask & 1U) != 0, (s.color_write_mask & 2U) != 0,
              (s.color_write_mask & 4U) != 0, (s.color_write_mask & 8U) != 0);
  if (s.cull_face) {
    glEnable(GL_CULL_FACE);
    glFrontFace(s.front_face_clockwise ? GL_CW : GL_CCW);
  } else
    glDisable(GL_CULL_FACE);
  if (s.scissor_right > s.scissor_left && s.scissor_bottom > s.scissor_top) {
    glEnable(GL_SCISSOR_TEST);
    glScissor(static_cast<GLint>(s.scissor_left * render_scale()),
              (272 - static_cast<GLint>(s.scissor_bottom)) * static_cast<GLint>(render_scale()),
              static_cast<GLsizei>((s.scissor_right - s.scissor_left) * render_scale()),
              static_cast<GLsizei>((s.scissor_bottom - s.scissor_top) * render_scale()));
  } else
    glDisable(GL_SCISSOR_TEST);
  GLuint texture{};
  float texture_scale_s = 1.0F, texture_scale_t = 1.0F;
  float texture_offset_s{}, texture_offset_t{};
  const auto sampled_address = normalize_target(s.texture_address);
  std::uint32_t closest_offset = 0xffffffffU;
  // Address overlap alone is insufficient: the game reuses VRAM for UI
  // atlases after a framebuffer has occupied the same range. A framebuffer
  // view must retain its pixel format and row stride, and untextured draws
  // must never bind a stale texture address.
  for (const auto &[address, target] : render_targets) {
    if (!batch.texture_width || !batch.texture_height || !s.texture_address || target.format != s.texture_format ||
        s.texture_buffer_width != target.stride ||
        target.stride == 0U || sampled_address < address)
      continue;
    const auto bytes_per_pixel = target.format == 3U ? 4U : 2U;
    const auto row_bytes = target.stride * bytes_per_pixel;
    const auto byte_offset = sampled_address - address;
    const auto x_bytes = byte_offset % row_bytes;
    const auto x = x_bytes / bytes_per_pixel;
    const auto y = byte_offset / row_bytes;
    if (x_bytes % bytes_per_pixel || x >= target.width ||
        y >= target.height || byte_offset >= closest_offset)
      continue;
    texture = target.color;
    closest_offset = byte_offset;
    texture_scale_s = batch.texture_width
                          ? static_cast<float>(batch.texture_width) /
                                target.width
                          : 1.0F;
    texture_scale_t = batch.texture_height
                          ? static_cast<float>(batch.texture_height) /
                                target.height
                          : 1.0F;
    texture_offset_s = static_cast<float>(x) / target.width;
    texture_offset_t = static_cast<float>(y) / target.height;
  }
  if (!texture)
    texture = upload_texture(batch.texture, batch.texture_width,
                             batch.texture_height, s.texture_address,
                             s.texture_content_hash);
  if (texture) {
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                    (s.texture_min_linear || s.texture_linear_filter)
                        ? GL_LINEAR
                        : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER,
                    (s.texture_mag_linear || s.texture_linear_filter)
                        ? GL_LINEAR
                        : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S,
                    s.texture_clamp_s ? GL_CLAMP_TO_EDGE : GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T,
                    s.texture_clamp_t ? GL_CLAMP_TO_EDGE : GL_REPEAT);
    const auto mode = s.texture_function;
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
    const bool decal = mode == 1;
    const bool blend = mode == 2;
    const GLint combine = decal ? (s.texture_alpha_used ? GL_INTERPOLATE : GL_REPLACE)
        : blend ? GL_INTERPOLATE : mode == 3 ? GL_REPLACE
        : mode == 4 ? GL_ADD : GL_MODULATE;
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, combine);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB, blend ? GL_CONSTANT : GL_TEXTURE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_RGB, GL_PRIMARY_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE2_RGB, GL_TEXTURE);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND2_RGB, blend ? GL_SRC_COLOR : GL_SRC_ALPHA);
    glTexEnvi(GL_TEXTURE_ENV, GL_RGB_SCALE, s.texture_color_double ? 2 : 1);
    const auto env = s.texture_environment_color;
    const GLfloat color[] = {(env & 255U)/255.f, ((env>>8)&255U)/255.f,
                             ((env>>16)&255U)/255.f, 1.f};
    glTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, color);
    const bool sample_alpha = s.texture_alpha_used && !decal;
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA,
              sample_alpha && mode != 3 ? GL_MODULATE : GL_REPLACE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_ALPHA,
              sample_alpha ? GL_TEXTURE : GL_PRIMARY_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_ALPHA, GL_PRIMARY_COLOR);
  } else
    glDisable(GL_TEXTURE_2D);
  GLenum mode = GL_TRIANGLES;
  switch (batch.type) {
  case 0:
    mode = GL_POINTS;
    break;
  case 1:
    mode = GL_LINES;
    break;
  case 2:
    mode = GL_LINE_STRIP;
    break;
  case 3:
    mode = GL_TRIANGLES;
    break;
  case 4:
    mode = GL_TRIANGLE_STRIP;
    break;
  default:
    return;
  }
  const float sx = 1.0F,
              sy = static_cast<float>(s.render_target_height) / 272.0F;
  glBegin(mode);
  for (const auto &v : batch.vertices) {
    const float x = v.position[0] * sx + v.position[3] * (sx - 1.0F);
    const float y = v.position[1] * sy + v.position[3] * (1.0F - sy);
    glColor4fv(v.color);
    if (texture) {
      const float tx = v.texture[0], ty = v.texture[1], q = v.texture[2];
      glTexCoord4f(tx * texture_scale_s + texture_offset_s * q,
                   ty * texture_scale_t + texture_offset_t * q, 0, q);
    }
    glVertex4f(x, y, 2.0F * v.position[2] - v.position[3],
               v.position[3]);
  }
  glEnd();
  glDisable(GL_SCISSOR_TEST);
  glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  glDepthMask(GL_TRUE);
}

#include "display_filter.hpp"

CpuFrame* captureForMenu{};
void render() {
  if (!context || !window || !presentation_window)
    return;
  const auto render_start = SDL_GetPerformanceCounter();
  if (SDL_GL_MakeCurrent(window, nullptr) != 0 ||
      SDL_GL_MakeCurrent(window, context) != 0) {
    std::fprintf(stderr, "[psprism:opengl] restore GL context: %s\n",
                 SDL_GetError());
    return;
  }
  std::vector<Batch> frames;
  {
    std::lock_guard lock(batch_mutex);
    frames = std::move(presented);
    presented.clear();
  }
  const auto display_address =
      display_framebuffer_address.load(std::memory_order_relaxed);
  CpuFrame cpu;
  {
    std::lock_guard lock(cpu_mutex);
    const auto found = cpu_frames.find(display_address);
    if (found != cpu_frames.end())
      cpu = found->second;
  }
  const bool cpu_source = framebuffer_sources.cpu_is_latest(display_address);
  std::uint32_t latest_target_address{};
  for (const auto &batch : frames) {
    auto *target = target_for(batch.state.render_target_address,
                              batch.state.render_target_width,
                              batch.state.render_target_height,
                              batch.state.render_target_stride,
                              batch.state.render_target_format);
    if (!target)
      continue;
    bind_framebuffer(GL_FRAMEBUFFER, target->framebuffer);
    glViewport(0, 0, target->width * render_scale(), target->height * render_scale());
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    latest_target_address = normalize_target(batch.state.render_target_address);
    draw_batch(batch);
  }
  bind_framebuffer(GL_FRAMEBUFFER, 0);
  const auto after_draw = SDL_GetPerformanceCounter();
  auto found = latest_target_address
                   ? render_targets.find(latest_target_address)
                   : render_targets.find(display_address);
  if (found == render_targets.end())
    found = render_targets.find(display_address);
  std::uint64_t before_present{};
  static DisplayFilter filter;
  const bool use_cpu = cpu_source || found == render_targets.end();
  if (!captureForMenu && filter.draw(use_cpu ? nullptr : &found->second, cpu)) {
    before_present = SDL_GetPerformanceCounter();
    present_software_frame(filter.frame);
  } else if (use_cpu) {
    before_present = SDL_GetPerformanceCounter();
    if (captureForMenu) *captureForMenu = cpu;
    else present_software_frame(cpu);
  } else {
    const auto &target = found->second;
    const auto copy_width = std::min(target.width, 480U) * render_scale();
    const auto copy_height = std::min(target.height, 272U) * render_scale();
    static CpuFrame target_copy;
    target_copy.width = copy_width;
    target_copy.height = copy_height;
    target_copy.pixels.resize(static_cast<std::size_t>(copy_width) *
                              copy_height * 4U);
    bind_framebuffer(GL_FRAMEBUFFER, target.framebuffer);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, copy_width, copy_height, GL_RGBA, GL_UNSIGNED_BYTE,
                 target_copy.pixels.data());
    bind_framebuffer(GL_FRAMEBUFFER, 0);
    const auto row_bytes = static_cast<std::size_t>(copy_width) * 4U;
    for (std::uint32_t y = 0; y < copy_height / 2U; ++y)
      for (std::size_t x = 0; x < row_bytes; ++x)
        std::swap(target_copy.pixels[y * row_bytes + x],
                  target_copy.pixels[(copy_height - 1U - y) * row_bytes + x]);
    for (std::size_t i = 3U; i < target_copy.pixels.size(); i += 4U)
      target_copy.pixels[i] = 255U;
    before_present = SDL_GetPerformanceCounter();
    if (captureForMenu) *captureForMenu = target_copy;
    else present_software_frame(target_copy);
  }
  const auto after_present = SDL_GetPerformanceCounter();
  static FILE* frame_trace = []() -> FILE* {
    const auto* path=std::getenv("RGL_FRAME_TIMES");
    if(!path)return nullptr;
    auto* f=std::fopen(path,"w");
    if(f)std::fprintf(f,"time_ms,interval_ms,render_ms,batches,display_serial\n");
    return f;
  }();
  static std::uint64_t previous_present{};
  if(frame_trace) {
    const double ms=1000.0/SDL_GetPerformanceFrequency();
    std::fprintf(frame_trace,"%.3f,%.3f,%.3f,%zu,%llu\n",
      after_present*ms,previous_present?(after_present-previous_present)*ms:0.0,
      (after_present-render_start)*ms,frames.size(),
      static_cast<unsigned long long>(display_serial.load()));
    if((display_serial.load()%60)==0)std::fflush(frame_trace);
  }
  previous_present=after_present;
  static std::uint64_t sample_start = SDL_GetTicks64();
  static std::uint32_t sample_frames{}, sample_batches{};
  static std::uint64_t draw_ticks{}, copy_ticks{}, present_ticks{};
  draw_ticks += after_draw - render_start;
  copy_ticks += before_present - after_draw;
  present_ticks += after_present - before_present;
  ++sample_frames;
  sample_batches += static_cast<std::uint32_t>(frames.size());
  const auto now = SDL_GetTicks64();
  if (now - sample_start >= 1000U) {
    if (verbose.load(std::memory_order_relaxed) ||
        std::getenv("RGL_RENDER_LOG"))
      std::fprintf(stderr,
                   "[psprism:opengl] present_fps=%.1f ge_batches=%u cpu_source=%u "
                   "targets=%zu display=%08x latest=%08x draw_ms=%.2f copy_ms=%.2f present_ms=%.2f\n",
                   sample_frames * 1000.0 / (now - sample_start),
                   sample_batches, cpu_source ? 1U : 0U, render_targets.size(),
                   display_address, latest_target_address,
                   draw_ticks * 1000.0 /
                       SDL_GetPerformanceFrequency() / sample_frames,
                   copy_ticks * 1000.0 /
                       SDL_GetPerformanceFrequency() / sample_frames,
                   present_ticks * 1000.0 /
                       SDL_GetPerformanceFrequency() / sample_frames);
    sample_start = now;
    sample_frames = sample_batches = 0;
    draw_ticks = copy_ticks = present_ticks = 0;
  }
}
} // namespace

void initialize_frontend() {
  if (window)
    return;
#ifdef _WIN32
  // The generated executable provides main and XAudio2 owns audio output.
  SDL_SetMainReady();
  constexpr auto sdl_subsystems = SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER;
#else
  constexpr auto sdl_subsystems = SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER;
#endif
  if (SDL_Init(sdl_subsystems) !=
      0) {
    std::fprintf(stderr, "SDL init: %s\n", SDL_GetError());
    return;
  }
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
  SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 0);
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
  SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
  window = SDL_CreateWindow("Rengoku GE renderer",
                            SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 960,
                            544, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
  if (!window) {
    std::fprintf(stderr, "SDL window: %s\n", SDL_GetError());
    return;
  }
  context = SDL_GL_CreateContext(window);
  if (!context) {
    std::fprintf(stderr, "OpenGL context: %s\n", SDL_GetError());
    return;
  }
  blend_color = reinterpret_cast<PFNGLBLENDCOLORPROC>(
      SDL_GL_GetProcAddress("glBlendColor"));
  blend_equation = reinterpret_cast<PFNGLBLENDEQUATIONPROC>(
      SDL_GL_GetProcAddress("glBlendEquation"));
  delete_framebuffers = reinterpret_cast<PFNGLDELETEFRAMEBUFFERSPROC>(
      SDL_GL_GetProcAddress("glDeleteFramebuffers"));
  delete_renderbuffers = reinterpret_cast<PFNGLDELETERENDERBUFFERSPROC>(
      SDL_GL_GetProcAddress("glDeleteRenderbuffers"));
  gen_framebuffers = reinterpret_cast<PFNGLGENFRAMEBUFFERSPROC>(
      SDL_GL_GetProcAddress("glGenFramebuffers"));
  bind_framebuffer = reinterpret_cast<PFNGLBINDFRAMEBUFFERPROC>(
      SDL_GL_GetProcAddress("glBindFramebuffer"));
  framebuffer_texture_2d = reinterpret_cast<PFNGLFRAMEBUFFERTEXTURE2DPROC>(
      SDL_GL_GetProcAddress("glFramebufferTexture2D"));
  check_framebuffer_status = reinterpret_cast<PFNGLCHECKFRAMEBUFFERSTATUSPROC>(
      SDL_GL_GetProcAddress("glCheckFramebufferStatus"));
  gen_renderbuffers = reinterpret_cast<PFNGLGENRENDERBUFFERSPROC>(
      SDL_GL_GetProcAddress("glGenRenderbuffers"));
  bind_renderbuffer = reinterpret_cast<PFNGLBINDRENDERBUFFERPROC>(
      SDL_GL_GetProcAddress("glBindRenderbuffer"));
  renderbuffer_storage = reinterpret_cast<PFNGLRENDERBUFFERSTORAGEPROC>(
      SDL_GL_GetProcAddress("glRenderbufferStorage"));
  framebuffer_renderbuffer = reinterpret_cast<PFNGLFRAMEBUFFERRENDERBUFFERPROC>(
      SDL_GL_GetProcAddress("glFramebufferRenderbuffer"));
  if (!blend_color || !blend_equation || !gen_framebuffers ||
      !bind_framebuffer || !framebuffer_texture_2d || !check_framebuffer_status ||
      !gen_renderbuffers || !bind_renderbuffer || !renderbuffer_storage ||
      !framebuffer_renderbuffer) {
    std::fprintf(stderr, "OpenGL context lacks required rendering functions\n");
    SDL_GL_DeleteContext(context);
    SDL_DestroyWindow(window);
    context = nullptr;
    window = nullptr;
    return;
  }
  int alpha_bits{}, double_buffer{};
  SDL_GL_GetAttribute(SDL_GL_ALPHA_SIZE, &alpha_bits);
  SDL_GL_GetAttribute(SDL_GL_DOUBLEBUFFER, &double_buffer);
  std::fprintf(stderr, "[psprism:opengl] gl alpha_bits=%d double_buffer=%d\n",
               alpha_bits, double_buffer);
  SDL_GL_SetSwapInterval(0);
  SDL_SetWindowTitle(window, "Rengoku GE renderer");
  presentation_window = SDL_CreateWindow(
      "Rengoku: The Tower of Purgatory", SDL_WINDOWPOS_CENTERED,
      SDL_WINDOWPOS_CENTERED, 960, 544, SDL_WINDOW_RESIZABLE |
          (std::getenv("RGL_FULLSCREEN") != nullptr
               ? SDL_WINDOW_FULLSCREEN_DESKTOP
               : 0U));
  if (!presentation_window) {
    std::fprintf(stderr, "[psprism:opengl] presentation window: %s\n",
                 SDL_GetError());
    return;
  }
  presentation_renderer =
      SDL_CreateRenderer(presentation_window, -1, SDL_RENDERER_SOFTWARE);
  if (!presentation_renderer) {
    std::fprintf(stderr, "[psprism:opengl] software renderer: %s\n",
                 SDL_GetError());
    return;
  }
  SDL_SetWindowMinimumSize(presentation_window, 480, 272);
  DisplaySettings initial;
  std::string scale, mode;
  std::ifstream("render-scale.txt") >> scale;
  std::ifstream("display-scale.txt") >> mode;
  if (const auto *value = std::getenv("RGL_RENDER_SCALE"))
    scale = value;
  if (const auto *value = std::getenv("RGL_DISPLAY_SCALE"))
    mode = value;
  if (scale.size() == 1 && scale[0] >= '1' && scale[0] <= '4')
    initial.scale = scale[0] - '0';
  if (mode == "integer" || mode == "stretch")
    initial.mode = mode;
  std::ifstream("filter.txt") >> filterIndex;
  if (const auto *value = std::getenv("RGL_FILTER"))
    filterIndex = std::atoi(value);
  if (filterIndex >= std::size(filterNames)) filterIndex = 0;
  std::ifstream("smoothing-percent.txt") >> smoothingPercent;
  if (const auto *value = std::getenv("RGL_SMOOTHING"))
    smoothingPercent = std::atoi(value);
  smoothingPercent = std::clamp(smoothingPercent, 0, 100);
  std::fprintf(stderr, "[filter] %s smooth=%d\n", filterNames[filterIndex], smoothingPercent);
  apply_display(initial);
  SDL_RendererInfo renderer_info{};
  SDL_GetRendererInfo(presentation_renderer, &renderer_info);
  std::fprintf(stderr, "[psprism:opengl] presentation renderer=%s flags=%x\n",
               renderer_info.name, renderer_info.flags);
  SDL_GL_MakeCurrent(window, context);
  glDisable(GL_CULL_FACE);
  glViewport(0, 0, 960, 544);
}
void set_verbose_logging(bool enabled) {
  verbose.store(enabled, std::memory_order_relaxed);
}
#include "terminal.hpp"
void run_event_loop() {
  initialize_frontend();
  if (!window || !context || !presentation_window)
    return;
  SDL_GameControllerEventState(SDL_ENABLE);
  for (int i = 0; i < SDL_NumJoysticks() && !game_controller; ++i) {
    if (!SDL_IsGameController(i)) continue;
    game_controller = SDL_GameControllerOpen(i);
    if (game_controller) {
      controller_id = SDL_JoystickInstanceID(
          SDL_GameControllerGetJoystick(game_controller));
      std::fprintf(stderr, "[psprism:opengl] gamepad connected: %s\n",
                   SDL_GameControllerName(game_controller));
    }
  }
#ifdef __linux__
  open_raw_dpad();
#endif
  DisplaySettings confirmed = display;
  auto finishPreview = [&](bool cancel) {
    if (cancel || SDL_GetTicks64() >= revert_at) {
      apply_display(confirmed);
    } else if (save_preference("render-scale.txt",
                               std::to_string(display.scale))) {
      confirmed.scale = display.scale;
      checkpoint_notification("Render scale saved");
    } else {
      apply_display(confirmed);
    }
    revert_at = 0;
    dirty = true;
  };
  auto menuInput = [&](SDL_Keycode code) {
    try {
      terminal::input(code, confirmed);
    } catch (const std::exception &error) {
      std::fprintf(stderr, "[terminal] %s\n", error.what());
      terminal::show(terminal::Page::Home);
      terminal::status = "OPERATION FAILED - CHECK LOG";
    }
  };
  revert_at = 0;
  while (!exit_requested.load(std::memory_order_relaxed)) {
    if (revert_at && SDL_GetTicks64() >= revert_at) {
      apply_display(confirmed);
      revert_at = 0;
      checkpoint_notification("Display restored");
    }
    const auto loop_start=SDL_GetPerformanceCounter();
    if (!terminal::active()) Runtime::instance().service_checkpoints();
    const auto loop_state=SDL_GetPerformanceCounter();
    if(checkpoint_status_until && SDL_GetTicks64() >= checkpoint_status_until) {
      SDL_SetWindowTitle(presentation_window,"Rengoku: The Tower of Purgatory");
      checkpoint_status_until=0;
    }
    SDL_Event e{};
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_WINDOWEVENT) terminal::redraw = true;
      if (e.type == SDL_CONTROLLERBUTTONDOWN && e.cbutton.which == controller_id &&
          e.cbutton.button == SDL_CONTROLLER_BUTTON_GUIDE) {
        if (revert_at) finishPreview(true);
        else if (terminal::active()) terminal::close();
        else terminal::open();
        continue;
      }
      if (e.type == SDL_QUIT ||
          (e.type == SDL_WINDOWEVENT &&
           e.window.event == SDL_WINDOWEVENT_CLOSE &&
           e.window.windowID == SDL_GetWindowID(presentation_window)))
        exit_requested.store(true, std::memory_order_relaxed);
      else if (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP) {
        const auto sym = e.key.keysym.sym;
        if ((sym == SDLK_RETURN || sym == SDLK_KP_ENTER) &&
            (e.key.keysym.mod & KMOD_ALT) && e.type == SDL_KEYDOWN) {
          if (!e.key.repeat) {
            const bool full = SDL_GetWindowFlags(presentation_window) & SDL_WINDOW_FULLSCREEN;
            if (SDL_SetWindowFullscreen(presentation_window,
                                        full ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP) != 0)
              checkpoint_notification(SDL_GetError());
            dirty = true;
            terminal::redraw = true;
          }
          continue;
        }
        if (terminal::active()) {
          if (e.type == SDL_KEYDOWN && !e.key.repeat) menuInput(sym);
          continue;
        }
        if (sym == SDLK_ESCAPE && !revert_at && e.type == SDL_KEYDOWN && !e.key.repeat) {
          terminal::open();
          continue;
        }
        if (!e.key.repeat && e.type == SDL_KEYDOWN) {
          if (sym == SDLK_F12) {
            const unsigned next = (filterIndex + 1) % std::size(filterNames);
            if (save_preference("filter.txt", std::to_string(next))) {
              filterIndex = next;
              checkpoint_notification(std::string("Filter: ") + filterNames[next]);
              std::fprintf(stderr, "[filter] %s\n", filterNames[next]);
              dirty = true;
            }
            continue;
          }
          if (sym == SDLK_F11) {
            const std::string mode = display.mode == "fit" ? "integer" :
                                     display.mode == "integer" ? "stretch" : "fit";
            if (save_preference("display-scale.txt", mode)) {
              confirmed.mode = mode;
              apply_display({display.scale, mode});
              checkpoint_notification("Display scaling saved: " + mode);
            }
            continue;
          }
          if (sym == SDLK_F9 || sym == SDLK_F10) {
            const auto scale = sym == SDLK_F10 ? std::min(4U, display.scale + 1)
                                               : std::max(1U, display.scale - 1);
            if (scale != display.scale) {
              apply_display({scale, display.mode});
              preview_scale = scale;
              revert_at = scale == confirmed.scale ? 0 : SDL_GetTicks64() + 10000;
            }
            continue;
          }
          if (revert_at && (sym == SDLK_RETURN || sym == SDLK_KP_ENTER ||
                            sym == SDLK_ESCAPE)) {
            finishPreview(sym == SDLK_ESCAPE);
            continue;
          }
        }
        if (e.key.repeat == 0 && e.type == SDL_KEYDOWN &&
            (e.key.keysym.sym == SDLK_F5 || e.key.keysym.sym == SDLK_F8)) {
          const char* configured = std::getenv("RGL_STATE_FILE");
          const auto path = configured ? std::filesystem::path(configured)
              : std::filesystem::current_path()/"states"/"slot1.rgs";
          if (e.key.keysym.sym == SDLK_F5) quicksave(path, !configured);
          else Runtime::instance().load_checkpoint(path);
        } else if (e.key.repeat == 0)
          key(e.key.keysym.sym, e.type == SDL_KEYDOWN);
      } else if (e.type == SDL_CONTROLLERDEVICEADDED && !game_controller &&
                 SDL_IsGameController(e.cdevice.which)) {
        game_controller = SDL_GameControllerOpen(e.cdevice.which);
        if (game_controller) {
          controller_id = SDL_JoystickInstanceID(
              SDL_GameControllerGetJoystick(game_controller));
          std::fprintf(stderr, "[psprism:opengl] gamepad connected: %s\n",
                       SDL_GameControllerName(game_controller));
        }
      } else if (e.type == SDL_CONTROLLERDEVICEREMOVED &&
                 e.cdevice.which == controller_id) {
        SDL_GameControllerClose(game_controller);
        game_controller = nullptr;
        controller_id = -1;
        controller_buttons.store(0, std::memory_order_relaxed);
        controller_x.store(0, std::memory_order_relaxed);
        controller_y.store(0, std::memory_order_relaxed);
        std::fprintf(stderr, "[psprism:opengl] gamepad disconnected\n");
      } else if (e.type == SDL_CONTROLLERAXISMOTION &&
                 e.caxis.which == controller_id) {
        if (terminal::active() || terminal::waitRelease) continue;
        if (e.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX)
          controller_x.store(e.caxis.value, std::memory_order_relaxed);
        else if (e.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY)
          controller_y.store(e.caxis.value, std::memory_order_relaxed);
      } else if ((e.type == SDL_CONTROLLERBUTTONDOWN ||
                 e.type == SDL_CONTROLLERBUTTONUP) &&
                 e.cbutton.which == controller_id) {
        if (terminal::active() || terminal::waitRelease) continue;
        const bool down = e.type == SDL_CONTROLLERBUTTONDOWN;
        if (revert_at && down && (e.cbutton.button == SDL_CONTROLLER_BUTTON_A ||
                                  e.cbutton.button == SDL_CONTROLLER_BUTTON_B)) {
          finishPreview(e.cbutton.button == SDL_CONTROLLER_BUTTON_B);
          terminal::waitRelease=true;
          continue;
        }
        std::uint32_t m{};
        switch (e.cbutton.button) {
        case SDL_CONTROLLER_BUTTON_DPAD_UP:
          m = psp_up;
          break;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
          m = psp_right;
          break;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
          m = psp_down;
          break;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
          m = psp_left;
          break;
        case SDL_CONTROLLER_BUTTON_A:
          m = psp_cross;
          break;
        case SDL_CONTROLLER_BUTTON_B:
          m = psp_circle;
          break;
        case SDL_CONTROLLER_BUTTON_X:
          m = psp_square;
          break;
        case SDL_CONTROLLER_BUTTON_Y:
          m = psp_triangle;
          break;
        case SDL_CONTROLLER_BUTTON_START:
          m = psp_start;
          break;
        case SDL_CONTROLLER_BUTTON_BACK:
          m = psp_select;
          break;
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:
          m = psp_l;
          break;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER:
          m = psp_r;
          break;
        default:
          break;
        }
        if (m) {
          update(controller_buttons, m, down);
          if (down)
            latched.fetch_or(m, std::memory_order_relaxed);
        }
      }
    }
    if (game_controller) {
      SDL_GameControllerUpdate();
      const auto held = [&](SDL_GameControllerButton button) {
        return SDL_GameControllerGetButton(game_controller, button) != 0;
      };
      std::uint32_t mask{};
      if (held(SDL_CONTROLLER_BUTTON_DPAD_UP)) mask |= psp_up;
      if (held(SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) mask |= psp_right;
      if (held(SDL_CONTROLLER_BUTTON_DPAD_DOWN)) mask |= psp_down;
      if (held(SDL_CONTROLLER_BUTTON_DPAD_LEFT)) mask |= psp_left;
      if (held(SDL_CONTROLLER_BUTTON_A)) mask |= psp_cross;
      if (held(SDL_CONTROLLER_BUTTON_B)) mask |= psp_circle;
      if (held(SDL_CONTROLLER_BUTTON_X)) mask |= psp_square;
      if (held(SDL_CONTROLLER_BUTTON_Y)) mask |= psp_triangle;
      if (held(SDL_CONTROLLER_BUTTON_START)) mask |= psp_start;
      if (held(SDL_CONTROLLER_BUTTON_BACK)) mask |= psp_select;
      if (held(SDL_CONTROLLER_BUTTON_LEFTSHOULDER)) mask |= psp_l;
      if (held(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)) mask |= psp_r;
      const auto x = SDL_GameControllerGetAxis(game_controller,
          SDL_CONTROLLER_AXIS_LEFTX);
      const auto y = SDL_GameControllerGetAxis(game_controller,
          SDL_CONTROLLER_AXIS_LEFTY);
      // Read the physical D-pad hat independently of the analog stick.
      const auto hat = SDL_JoystickGetHat(
          SDL_GameControllerGetJoystick(game_controller), 0);
      if (hat & SDL_HAT_UP) mask |= psp_up;
      if (hat & SDL_HAT_RIGHT) mask |= psp_right;
      if (hat & SDL_HAT_DOWN) mask |= psp_down;
      if (hat & SDL_HAT_LEFT) mask |= psp_left;
#ifdef __linux__
      poll_raw_dpad();
      if (raw_dpad_x < -16000) mask |= psp_left;
      if (raw_dpad_x > 16000) mask |= psp_right;
      if (raw_dpad_y < -16000) mask |= psp_up;
      if (raw_dpad_y > 16000) mask |= psp_down;
      const auto now = SDL_GetTicks();
      if (static_cast<Sint32>(raw_dpad_until[0] - now) > 0) mask |= psp_up;
      if (static_cast<Sint32>(raw_dpad_until[1] - now) > 0) mask |= psp_right;
      if (static_cast<Sint32>(raw_dpad_until[2] - now) > 0) mask |= psp_down;
      if (static_cast<Sint32>(raw_dpad_until[3] - now) > 0) mask |= psp_left;
#endif
      if (terminal::active() || terminal::waitRelease) {
        if (y < -20000)
          mask |= psp_up;
        if (y > 20000)
          mask |= psp_down;
        if (x < -20000)
          mask |= psp_left;
        if (x > 20000)
          mask |= psp_right;
        auto pressed = mask & ~terminal::lastPad;
        terminal::lastPad = mask;
        if (!mask)
          terminal::waitRelease = false;
        if (terminal::active() && !terminal::waitRelease) {
          if (pressed & psp_circle)
            menuInput(SDLK_ESCAPE);
          else if (pressed & psp_cross)
            menuInput(SDLK_RETURN);
          else if (pressed & psp_up)
            menuInput(SDLK_UP);
          else if (pressed & psp_down)
            menuInput(SDLK_DOWN);
          else if (pressed & psp_left)
            menuInput(SDLK_LEFT);
          else if (pressed & psp_right)
            menuInput(SDLK_RIGHT);
        }
        terminal::clearInput();
      } else {
        const auto previous =
            controller_buttons.exchange(mask, std::memory_order_relaxed);
        latched.fetch_or(mask & ~previous, std::memory_order_relaxed);
        controller_x.store(x, std::memory_order_relaxed);
        controller_y.store(y, std::memory_order_relaxed);
        if (std::getenv("RGL_GAMEPAD_LOG") != nullptr &&
            (mask != previous || std::abs(x) > 8000 || std::abs(y) > 8000)) {
          static std::uint32_t log_count{};
          if (++log_count % 30U == 1U || mask != previous)
            std::fprintf(stderr,
                         "[psprism:gamepad] buttons=%06x hat=%u x=%d y=%d\n",
                         mask, hat, x, y);
        }
      }
    }
    const auto loop_input = SDL_GetPerformanceCounter();
    if (terminal::active())
      terminal::draw();
    else if (dirty.exchange(false, std::memory_order_relaxed))
      render();
    const auto loop_render=SDL_GetPerformanceCounter();
    SDL_Delay(terminal::active()?8:1);
    const auto loop_end=SDL_GetPerformanceCounter();
    const double loop_ms=1000.0/SDL_GetPerformanceFrequency();
    if(std::getenv("RGL_FRAME_TIMES") && (loop_end-loop_start)*loop_ms>25.0)
      std::fprintf(stderr,"[loop-stall] time_ms=%.3f state_ms=%.3f input_ms=%.3f render_ms=%.3f sleep_ms=%.3f\n",
        loop_end*loop_ms,(loop_state-loop_start)*loop_ms,(loop_input-loop_state)*loop_ms,
        (loop_render-loop_input)*loop_ms,(loop_end-loop_render)*loop_ms);
  }
  terminal::close();
  terminal::shell.reset();
#ifdef __linux__
  if (raw_dpad_fd >= 0) { close(raw_dpad_fd); raw_dpad_fd = -1; }
#endif
  if (game_controller) {
    SDL_GameControllerClose(game_controller);
    game_controller = nullptr;
    controller_id = -1;
  }
}
void request_frontend_exit() {
  exit_requested.store(true, std::memory_order_relaxed);
}
void present_frame(const std::uint8_t *pixels, std::uint32_t stride,
                   std::uint32_t width, std::uint32_t height,
                   std::uint32_t format, std::uint32_t address) {
  if (!pixels || !width || !height)
    return;
  display_serial.fetch_add(1,std::memory_order_relaxed);
  const auto framebuffer_address = normalize_target(address);
  auto converted = convert_frame(pixels, stride, width, height, format);
  const bool changed =
      framebuffer_sources.record_cpu_frame(framebuffer_address, converted);
  {
    std::lock_guard lock(cpu_mutex);
    if (changed || !cpu_frames.contains(framebuffer_address))
      cpu_frames[framebuffer_address] = {
          std::move(converted), width, height, framebuffer_address};
  }
  display_framebuffer_address.store(framebuffer_address,
                                    std::memory_order_relaxed);
  present_ge_frame();
}
void present_ge_frame() {
  latched.store(0, std::memory_order_relaxed);
  {
    std::lock_guard lock(batch_mutex);
    if (!pending.empty())
      presented = std::move(pending);
  }
  dirty.store(true, std::memory_order_relaxed);
}
void checkpoint_notification(const std::string& message) {
  if(presentation_window) {
    const auto title=std::string("Rengoku: The Tower of Purgatory | ")+message;
    SDL_SetWindowTitle(presentation_window,title.c_str());
    checkpoint_status_until=SDL_GetTicks64()+3000;
  }
}
void reset_checkpoint_renderer() {
  SDL_GL_MakeCurrent(window,context);
  std::scoped_lock lock(batch_mutex,cpu_mutex);
  building.clear();pending.clear();presented.clear();cpu_frames.clear();
  framebuffer_sources.reset();
  for(auto& [key,t]:texture_cache)glDeleteTextures(1,&t.id);
  texture_cache.clear();
  clear_render_targets();
  buttons=0;controller_buttons=0;latched=0;raw_dpad_latched=0;
  dirty=true;
}
void begin_ge_frame() {
  std::lock_guard lock(batch_mutex);
  building.clear();
}
void end_ge_frame() {
  std::lock_guard lock(batch_mutex);
  pending.insert(pending.end(), std::make_move_iterator(building.begin()),
                 std::make_move_iterator(building.end()));
  building.clear();
}
void submit_ge_primitive(
    std::uint32_t type, std::vector<GeometryVertex> vertices,
    std::shared_ptr<const std::vector<std::uint8_t>> texture, std::uint32_t tw,
    std::uint32_t th, GeometryState state) {
  framebuffer_sources.record_ge_write(normalize_target(state.render_target_address));
  cache_metrics.record_vertex_buffer(false,
                                     vertices.size() * sizeof(GeometryVertex));
  std::lock_guard lock(batch_mutex);
  building.push_back(
      {type, std::move(vertices), std::move(texture), tw, th, state});
}
ControllerState controller_state() {
  ControllerState result;
  result.buttons = buttons.load(std::memory_order_relaxed) |
                   controller_buttons.load(std::memory_order_relaxed) |
                   latched.load(std::memory_order_relaxed) |
                   raw_dpad_latched.exchange(0, std::memory_order_relaxed);
  const auto a = analog_directions.load(std::memory_order_relaxed);
  const auto axis = [](int value) -> std::uint8_t {
    if (std::abs(value) < 8000) return 128U;
    return static_cast<std::uint8_t>(std::clamp(
        128 + value * 127 / 32767, 0, 255));
  };
  result.analog_x = (a & (analog_left | analog_right))
      ? static_cast<std::uint8_t>(128 + ((a & analog_right) ? 127 : 0) -
                                  ((a & analog_left) ? 127 : 0))
      : axis(controller_x.load(std::memory_order_relaxed));
  result.analog_y = (a & (analog_up | analog_down))
      ? static_cast<std::uint8_t>(128 + ((a & analog_down) ? 127 : 0) -
                                  ((a & analog_up) ? 127 : 0))
      : axis(controller_y.load(std::memory_order_relaxed));
  return result;
}
void present_dialog(DialogModel model) {
  DialogResult result;
  result.id = model.id;
  result.affirmative = true;
  result.selected_item = model.selected_item;
  for (const auto &field : model.fields)
    result.field_text.push_back(field.text);
  std::lock_guard lock(dialog_mutex);
  completed_dialog = std::move(result);
}
std::optional<DialogResult> poll_dialog_result(std::uint64_t id) {
  std::lock_guard lock(dialog_mutex);
  if (!completed_dialog || completed_dialog->id != id)
    return std::nullopt;
  auto result = std::move(completed_dialog);
  completed_dialog.reset();
  return result;
}
void dismiss_dialog(std::uint64_t id) {
  std::lock_guard lock(dialog_mutex);
  if (completed_dialog && completed_dialog->id == id)
    completed_dialog.reset();
}
bool dialog_visible() { return false; }
ge::CacheMetrics ge_cache_metrics() { return cache_metrics.snapshot(); }
void reset_ge_cache_metrics() { cache_metrics.reset(); }
} // namespace refract::host
