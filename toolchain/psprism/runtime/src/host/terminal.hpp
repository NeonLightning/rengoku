// Included by the SDL frontend. All menu state and textures live on its thread.
namespace terminal {
namespace fs = std::filesystem;
enum class Page { Closed, Home, Graphics, Audio, Saves, Actions, Confirm, Cheats, Exit };
Page page = Page::Closed;
int cursor{}, saveRow{}, actionRow{};
unsigned candidateScale{};
bool waitRelease{}, redraw{};
Uint32 lastPad{};
std::string status;
CpuFrame frozen;
DisplayFilter previewFilter;
using Texture = std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)>;
Texture picture(nullptr, SDL_DestroyTexture);
struct Entry {
  fs::path path;
  fs::file_time_type time;
  std::string name;
};
std::vector<Entry> saves;
bool active() { return page != Page::Closed; }
bool fullscreen() {
  return SDL_GetWindowFlags(presentation_window) & SDL_WINDOW_FULLSCREEN;
}
std::string resolution(unsigned scale) {
  return std::to_string(scale) + "X  " + std::to_string(480 * scale) + "X" +
         std::to_string(272 * scale);
}
std::string timestamp(std::time_t t, const char *format) {
  char buffer[48]{};
  if (auto *date = std::localtime(&t))
    std::strftime(buffer, sizeof buffer, format, date);
  return buffer;
}
void scan() {
  saves.clear();
  for (auto dir : {fs::path("states"), fs::path("states/quicksaves")}) {
    std::error_code ec;
    if (fs::is_symlink(dir, ec))
      continue;
    fs::directory_iterator it(dir, ec), end;
    for (; !ec && it != end; it.increment(ec)) {
      const auto &p = it->path();
      if (p.extension() != ".rgs" || it->is_symlink(ec) ||
          !it->is_regular_file(ec))
        continue;
      auto name = p.stem().string();
      if (dir.has_parent_path()) {
        if (name != "previous" && name != "older")
          continue;
        name += " quicksave";
      } else if (name == "slot1")
        name = "Quicksave";
      auto time = it->last_write_time(ec);
      if (!ec)
        saves.push_back({p, time, name});
    }
  }
  std::sort(saves.begin(), saves.end(),
            [](auto &a, auto &b) { return a.time > b.time; });
}
std::string operation() {
  return actionRow == 0 ? "LOAD" : actionRow == 1 ? "OVERWRITE" : "DELETE";
}
std::vector<std::string> rows() {
  switch (page) {
  case Page::Home:
    return {"Resume", "Graphics", "Audio", "Save states", "Quicksave", "Cheats", "Exit game"};
  case Page::Cheats:
  {
    std::vector<std::string> result;
    for (auto &choice : ::rengoku::cheats::choices)
      result.emplace_back(choice.label);
    return result;
  }
  case Page::Graphics:
    return {"Render scale", "Display scaling", "Filter", "Smoothing",
            "Fullscreen"};
  case Page::Audio:
    return {"Game volume", "Mute"};
  case Page::Saves: {
    std::vector<std::string> result{" + New save state"};
    for (auto &entry : saves)
      result.push_back(entry.name);
    return result;
  }
  case Page::Actions:
    return {"Load", "Overwrite", "Delete"};
  case Page::Exit:
    return {"Cancel","Exit game"};
  case Page::Confirm:
    return {"Cancel", "Confirm " + operation()};
  default:
    return {};
  }
}
void show(Page next, int index = 0) {
  page = next;
  cursor = index;
  status.clear();
  redraw = true;
  if (next == Page::Graphics)
    candidateScale = display.scale;
  if (next == Page::Saves) {
    scan();
    cursor = std::min(cursor, int(saves.size()));
  }
}
void clearInput() {
  buttons = 0;
  controller_buttons = 0;
  latched = 0;
  raw_dpad_latched = 0;
  analog_directions = 0;
  controller_x = 0;
  controller_y = 0;
}
void open() {
  if (!pause_for_terminal(true))
    return;
  clearInput();
  lastPad = 0;
  waitRelease = true;
  frozen = {};
  // Read the unfiltered frame once, while the guest and GE are stationary.
  captureForMenu = &frozen;
  render();
  captureForMenu = nullptr;
  show(Page::Home);
  std::fprintf(stderr, "[terminal] paused %ux%u\n", frozen.width,
               frozen.height);
}
void close() {
  if (!active())
    return;
  picture.reset();
  frozen = {};
  saves.clear();
  show(Page::Closed);
  clearInput();
  waitRelease = true;
  apply_display(display);
  pause_for_terminal(false);
  std::fprintf(stderr, "[terminal] resumed\n");
}
void back() {
  switch (page) {
  case Page::Home:
    close();
    break;
  case Page::Graphics:
    show(Page::Home, 1);
    break;
  case Page::Audio:
    show(Page::Home, 2);
    break;
  case Page::Saves:
    show(Page::Home, 3);
    break;
  case Page::Actions:
    show(Page::Saves, saveRow);
    break;
  case Page::Exit:
    show(Page::Home, 6);
    break;
  case Page::Cheats:
    show(Page::Home, 5);
    break;
  case Page::Confirm:
    show(Page::Actions, actionRow);
    break;
  default:
    break;
  }
}
void writeSave(const fs::path &path, bool rotate = false) {
  if (!quicksave(path, rotate)) {
    status = "SAVE FAILED - CHECK LOG";
    return;
  }
  if (!frozen.pixels.empty())
    save_preview(frozen);
  else
    pending_preview.clear();
  if (page != Page::Home)
    show(Page::Saves, 1);
  status = "STATE SAVED";
}
void commit() {
  auto entry = saves.at(saveRow - 1);
  std::error_code ec;
  if (fs::is_symlink(entry.path, ec) ||
      fs::last_write_time(entry.path, ec) != entry.time || ec) {
    show(Page::Saves);
    status = "STATE CHANGED - REFRESHED";
    return;
  }
  if (actionRow == 0) {
    if (Runtime::instance().load_checkpoint(entry.path))
      close();
    else {
      show(Page::Actions);
      status = "LOAD FAILED - CHECK LOG";
    }
  } else if (actionRow == 1) {
    writeSave(entry.path, entry.path.filename() == "slot1.rgs");
  } else {
    if (!fs::remove(entry.path, ec)) {
      status = "DELETE FAILED";
      return;
    }
    auto thumb = entry.path;
    thumb += ".bmp";
    if (fs::is_regular_file(thumb, ec))
      fs::remove(thumb, ec);
    show(Page::Saves, saveRow);
    status = "STATE DELETED";
  }
}
int unmuted = 100;
void adjust(int direction, bool enter, DisplaySettings &confirmed) {
  auto &audio = playback_volume();
  if (page == Page::Audio) {
    int level = audio.load();
    if (cursor == 0)
      level = std::clamp(level + direction * 10, 0, 100);
    else if (level) {
      unmuted = level;
      level = 0;
    } else
      level = unmuted;
    audio.store(level);
    return;
  }
  if (page != Page::Graphics)
    return;
  if (cursor == 0) {
    if (!enter)
      candidateScale = std::clamp(int(candidateScale) + direction, 1, 4);
    else if (candidateScale != display.scale) {
      close();
      apply_display({candidateScale, display.mode});
      preview_scale = candidateScale;
      revert_at = SDL_GetTicks64() + 10000;
    }
  } else if (cursor == 1) {
    static const std::string modes[] = {"fit", "integer", "stretch"};
    int mode = display.mode == "fit" ? 0 : display.mode == "integer" ? 1 : 2;
    auto next = modes[(mode + direction + 3) % 3];
    if (save_preference("display-scale.txt", next))
      display.mode = confirmed.mode = next;
    else
      status = "SETTING NOT SAVED";
  } else if (cursor == 2) {
    int n = int(std::size(filterNames));
    int next = (int(filterIndex) + direction + n) % n;
    if (save_preference("filter.txt", std::to_string(next)))
      filterIndex = next;
    else
      status = "SETTING NOT SAVED";
  } else if (cursor == 3) {
    int next = std::clamp(smoothingPercent + direction * 10, 0, 100);
    if (save_preference("smoothing-percent.txt", std::to_string(next)))
      smoothingPercent = next;
    else
      status = "SETTING NOT SAVED";
  } else if (SDL_SetWindowFullscreen(
                 presentation_window,
                 fullscreen() ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP) != 0)
    status = "FULLSCREEN UNAVAILABLE";
}
void input(SDL_Keycode key, DisplaySettings &confirmed) {
  redraw = true;
  status.clear();
  if (key == SDLK_ESCAPE || key == SDLK_l || key == SDLK_BACKSPACE) {
    back();
    return;
  }
  if (key == SDLK_UP || key == SDLK_DOWN) {
    int count = int(rows().size());
    cursor = (cursor + (key == SDLK_UP ? -1 : 1) + count) % count;
    if (page == Page::Graphics)
      candidateScale = display.scale;
    return;
  }
  bool enter = key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_k;
  if (page == Page::Cheats) {
    if (enter || key == SDLK_LEFT || key == SDLK_RIGHT)
      ::rengoku::cheats::toggle(cursor);
    return;
  }
  if (page == Page::Graphics || page == Page::Audio) {
    if (enter || key == SDLK_LEFT || key == SDLK_RIGHT)
      adjust(key == SDLK_LEFT ? -1 : 1, enter, confirmed);
    return;
  }
  if (!enter)
    return;
  switch (page) {
  case Page::Home:
    if (cursor == 0)
      close();
    else if (cursor == 1)
      show(Page::Graphics);
    else if (cursor == 2)
      show(Page::Audio);
    else if (cursor == 3)
      show(Page::Saves);
    else if (cursor == 5)
      show(Page::Cheats);
    else if (cursor == 6)
      show(Page::Exit);
    else {
      auto *custom = std::getenv("RGL_STATE_FILE");
      writeSave(custom ? fs::path(custom) : fs::path("states/slot1.rgs"),
                !custom);
    }
    break;
  case Page::Saves:
    if (cursor) {
      saveRow = cursor;
      show(Page::Actions);
    } else {
      auto name = timestamp(std::time(nullptr), "%Y-%m-%d %H-%M-%S");
      fs::path path;
      int i = 0;
      do {
        path = fs::path("states") /
               (name + (i ? "-" + std::to_string(i) : "") + ".rgs");
        ++i;
      } while (fs::exists(fs::symlink_status(path)));
      writeSave(path);
    }
    break;
  case Page::Actions:
    actionRow = cursor;
    show(Page::Confirm);
    break;
  case Page::Exit:
    if (cursor) exit_requested.store(true, std::memory_order_relaxed);
    else back();
    break;
  case Page::Confirm:
    if (cursor)
      commit();
    else
      back();
    break;
  default:
    break;
  }
}
// Cross-section of the suspension assembly. Mirror the ribs around the
// column, leaving the optics above the preview when it opens.
void suspension(double x, double y, double &light, double &glow) {
  double d = std::abs(x - 361.);
  if (d >= 116 || y >= 248)
    return;
  auto square = [](double a) { return a * a; };
  auto ridge = [&](double z) {
    return .05 + .22 * (1 - z * z) + .44 * std::exp(-square(5 * (z + .42))) +
           .18 * std::exp(-square(13 * (z - .86)));
  };
  double r = std::hypot(d, y - 61);
  double t = std::atan2(y - 61, d);
  // Swept outer conduits and their crimped retaining bands.
  light = .035 + .018 * std::cos(d * .33 + y * .08);
  for (int k = 0; k < 4; k++) {
    double bend = 91. + k * 6. - 26. * std::sin(y * .018 + k * .34);
    double z = (d - bend) / 3.8;
    if (std::abs(z) < 1)
      light = ridge(z) * (.44 + .25 * std::cos(1.75 * y + .42 * d + z * z));
  }
  double spine = 11 + 4 * std::cos(.041 * y);
  if (y > 62) {
    double u = std::clamp((d - spine) / 76., 0., 1.);
    // The rib tips sweep back toward the central bearings.
    double arc = y - 24 * std::sin(u * 2.9) + 17 * u * u;
    double rib = std::remainder(arc, 17.);
    double width = 6.9 - 3 * u;
    if (d < spine + 76 && d > spine - 3) {
      light = .042 + .04 * std::cos(d * .8 + y * .4);
      if (std::abs(rib) < width) {
        double z = rib / width;
        light = ridge(z) * (.48 + .52 * std::sin(3.14 * u));
        if (d > spine + 66)
          light *= .52 + .24 * std::sin(d * 3);
        if (std::abs(z - .32) < .12)
          light *= .24;
      }
    }
    double pitch = std::remainder(y + .038 * d * d, 14.);
    if (d < spine + 5 * std::cos(pitch * .33)) {
      light =
          (.34 + .31 * std::cos(pitch * .44)) * (.63 + .3 * std::sin(.7 * d));
      if (d < 2.3) {
        light = .02;
        glow = .24 + .15 * std::cos(y * .45);
      }
    }
  }
  // Nested pressure rings, radial notches and recessed central aperture.
  if (r < 64) {
    light = .025;
    for (double ring : {59., 48., 34., 23.}) {
      double z = (r - ring) / 3.5;
      if (std::abs(z) < 1)
        light = ridge(z) * (.64 - .32 * std::sin(t));
    }
    if (r > 50 && r < 54)
      light = .18 + .15 * std::cos(96 * t);
    if (r > 37 && r < 45) {
      double sector = std::remainder(t, 3.14159265 / 12.);
      double z = sector * 8.4;
      if (std::abs(z) < 1)
        light = ridge(z) * (.82 - .032 * (r - 37));
      if (std::abs(sector) < .018 && r > 40)
        glow = .7;
    }
    if (r < 30) {
      light += .095 * (1 + std::cos(12 * t + .25 * r));
      glow += .5 * std::exp(-square((r - 19) / 1.8));
    }
    if (r < 17) {
      light = .028 + .14 * std::exp(-square((r - 15) / 1.1));
      double iris = std::hypot(1.7 * d, (y - 61) * .83);
      glow =
          1.25 * std::exp(-square(iris / 6)) + .36 * std::exp(-square(r / 12));
      light += .9 * std::exp(-square(iris / 2.25));
    }
  }
  double fade =
      std::clamp((116 - d) / 23., 0., 1.) * std::clamp((231 - y) / 24., 0., 1.);
  light *= fade;
  glow *= fade;
}

// Build once at 2x. Text and previews remain separate from the guest image.
constexpr Uint32 phosphor = 0xede1c5, bone = 0xe6dfc9, ember = 0xff7046,
                 muted = 0xb7b3a4;
Texture shell(nullptr, SDL_DestroyTexture);
void makeShell() {
  constexpr int W = 960, H = 544;
  std::vector<Uint32> pixels(W * H);
  for (int j = 0; j < H; j++)
    for (int i = 0; i < W; i++) {
      double x = i * .5, y = j * .5, v = std::min(y, 272. - y);
      auto &pixel = pixels[j * W + i];
      double light = 0, glow = 0;
      suspension(x, y, light, glow);
      // A tapering spine curls into the horizontal rails at the ends.
      double axis = 11 + 46 * std::exp(-v / 18.) + 3 * std::sin(y * .055);
      double u = x - axis;
      double pitch = y + .021 * u * u + 2 * std::sin(y * .075);
      double rib = std::pow(.5 + .5 * std::cos(pitch * .61), 2);
      if (std::abs(u) < 12 + rib * 5) {
        glow = 0;
        light = .08 + (.3 + .55 * rib) * (.5 + .5 * std::sin(u * 1.2)) *
                          (1 - std::abs(u) / 21.);
        if (std::abs(u) < 2)
          glow = .15 + .6 * rib;
      }
      auto tube = [&](double d, double t, double radius) {
        if (std::abs(d) >= radius)
          return;
        double z = d / radius;
        double rings = .64 + .36 * std::cos(t * 1.45 + z * z);
        light =
            (.18 * (1 - z * z) + .65 * std::exp(-12 * (z + .3) * (z + .3))) *
            rings;
        glow = 0;
      };
      for (int k = 0; k < 3; k++) {
        double bend =
            27. + k * 5 + 55 * std::exp(-v / 14.) + 4 * std::sin(.06 * y + k);
        tube(x - bend + 12, y + x * .45, 3.2);
        tube(v - (3 + k * 4 + 5 * std::sin(x * .023 + k) +
                  36 * std::exp(-x / 23.)),
             x, 2.8);
      }
      double iris = std::hypot((x - 16.) * .85, y - 135.);
      if (iris < 12) {
        glow = 0;
        light = .3 + .3 * std::sin(iris * 1.6);
        if (iris < 6) {
          glow = 1 - iris / 6;
          light = 0;
        }
      }
      auto channel = [&](int metal, int red) {
        return unsigned(std::clamp(light * metal + red * glow + 5., 0., 255.));
      };
      pixel = 0xff000000u | (channel(207, 255) << 16) |
              (channel(191, 49) << 8) | channel(169, 17);
    }
  shell.reset(SDL_CreateTexture(presentation_renderer, SDL_PIXELFORMAT_ARGB8888,
                                SDL_TEXTUREACCESS_STATIC, W, H));
  if (shell)
    SDL_UpdateTexture(shell.get(), nullptr, pixels.data(), W * 4);
}
// Independent of guest resolution, display scaling and post-processing.
// Snap shared edges once, so fractional scaling never leaves a one-pixel gap.
SDL_Rect viewport{};
SDL_Rect screenRect(int x, int y, int w, int h) {
  auto px = [](int u) { return (u * viewport.w + 240) / 480; };
  auto py = [](int v) { return (v * viewport.h + 136) / 272; };
  return {viewport.x + px(x), viewport.y + py(y), px(x + w) - px(x),
          py(y + h) - py(y)};
}
void box(int x, int y, int w, int h, Uint32 c) {
  SDL_SetRenderDrawColor(presentation_renderer, c >> 16, (c >> 8) & 255,
                         c & 255, 255);
  SDL_Rect rect = screenRect(x, y, w, h);
  SDL_RenderFillRect(presentation_renderer, &rect);
}
void text(int x, int y, std::string_view message, Uint32 color = bone,
          int zoom = 1) {
  static constexpr std::string_view alphabet =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-+.:/%<>[]_!?";
  static constexpr Uint8 glyph[][5] = {
      {126, 17, 17, 17, 126}, {127, 73, 73, 73, 54}, {62, 65, 65, 65, 34},
      {127, 65, 65, 34, 28},  {127, 73, 73, 73, 65}, {127, 9, 9, 9, 1},
      {62, 65, 73, 73, 122},  {127, 8, 8, 8, 127},   {0, 65, 127, 65, 0},
      {32, 64, 65, 63, 1},    {127, 8, 20, 34, 65},  {127, 64, 64, 64, 64},
      {127, 2, 12, 2, 127},   {127, 4, 8, 16, 127},  {62, 65, 65, 65, 62},
      {127, 9, 9, 9, 6},      {62, 65, 81, 33, 94},  {127, 9, 25, 41, 70},
      {38, 73, 73, 73, 50},   {1, 1, 127, 1, 1},     {63, 64, 64, 64, 63},
      {31, 32, 64, 32, 31},   {63, 64, 56, 64, 63},  {99, 20, 8, 20, 99},
      {7, 8, 112, 8, 7},      {97, 81, 73, 69, 67},  {62, 81, 73, 69, 62},
      {0, 66, 127, 64, 0},    {98, 81, 73, 73, 70},  {34, 65, 73, 73, 54},
      {24, 20, 18, 127, 16},  {39, 69, 69, 69, 57},  {60, 74, 73, 73, 48},
      {1, 113, 9, 5, 3},      {54, 73, 73, 73, 54},  {6, 73, 73, 41, 30},
      {8, 8, 8, 8, 8},        {8, 8, 62, 8, 8},      {0, 96, 96, 0, 0},
      {0, 54, 54, 0, 0},      {32, 16, 8, 4, 2},     {99, 19, 8, 100, 99},
      {8, 20, 34, 65, 0},     {0, 65, 34, 20, 8},    {0, 127, 65, 65, 0},
      {0, 65, 65, 127, 0},    {64, 64, 64, 64, 64},  {0, 0, 95, 0, 0},
      {2, 1, 81, 9, 6}};
  static_assert(std::size(glyph) == alphabet.size());
  for (unsigned char ch : message) {
    auto idx = alphabet.find(char(std::toupper(ch)));
    if (idx == alphabet.npos && ch != ' ')
      idx = alphabet.size() - 1;
    if (idx != alphabet.npos)
      for (int a = 0; a < 5; a++)
        for (int b = 0; b < 7; b++)
          if (glyph[idx][a] & (1 << b))
            box(x + a * zoom, y + b * zoom, zoom, zoom, color);
    x += 6 * zoom;
  }
}
std::string shortName(std::string s, size_t n) {
  return s.size() > n ? s.substr(0, n - 3) + "..." : s;
}
void framePicture(const CpuFrame &src) {
  if (src.pixels.empty())
    return;
  picture.reset(SDL_CreateTexture(presentation_renderer, SDL_PIXELFORMAT_RGBA32,
                                  SDL_TEXTUREACCESS_STATIC, src.width,
                                  src.height));
  if (picture)
    SDL_UpdateTexture(picture.get(), nullptr, src.pixels.data(), src.width * 4);
}
void pane() {
  picture.reset();
  std::string heading = "CURRENT FRAME", info, hint;
  SDL_Rect field{274, 112, 174, 99}, dst = field, crop{};
  bool detail = false;
  int index =
      page == Page::Saves
          ? cursor
          : (page == Page::Actions || page == Page::Confirm ? saveRow : 0);
  if (index) {
    const auto &entry = saves.at(index - 1);
    auto path = entry.path;
    path += ".bmp";
    auto utf = path.u8string();
    if (auto *surface =
            SDL_LoadBMP(reinterpret_cast<const char *>(utf.c_str()))) {
      picture.reset(
          SDL_CreateTextureFromSurface(presentation_renderer, surface));
      SDL_FreeSurface(surface);
    }
    heading =
        "STATE " + std::to_string(index) + " / " + std::to_string(saves.size());
    info = shortName(entry.name, 30);
    auto time = std::chrono::file_clock::to_sys(entry.time);
    hint = timestamp(std::chrono::system_clock::to_time_t(time),
                     "%Y-%m-%d   %H:%M:%S");
  } else if (page == Page::Graphics) {
    heading = "SIGNAL PREVIEW";
    if (cursor == 0) {
      info = resolution(candidateScale);
      hint = "ESTIMATE / ENTER OR A TO TEST";
      if (!frozen.pixels.empty()) {
        CpuFrame sample;
        sample.width = 480 * candidateScale;
        sample.height = 272 * candidateScale;
        sample.pixels.resize(sample.width * sample.height * 4);
        for (unsigned y = 0; y < sample.height; y++)
          for (unsigned x = 0; x < sample.width; x++) {
            auto from = (y * frozen.height / sample.height) * frozen.width +
                        x * frozen.width / sample.width;
            std::memcpy(sample.pixels.data() + 4 * (y * sample.width + x),
                        frozen.pixels.data() + 4 * from, 4);
          }
        framePicture(sample);
        crop = {int(sample.width) / 2 - int(60 * candidateScale),
                int(sample.height) / 2 - int(34 * candidateScale),
                int(120 * candidateScale), int(68 * candidateScale)};
        detail = true;
      }
    } else if (cursor == 1 || cursor == 4) {
      SDL_DisplayMode monitor{};
      SDL_GetCurrentDisplayMode(SDL_GetWindowDisplayIndex(presentation_window),
                                &monitor);
      int w = monitor.w, h = monitor.h;
      if (w <= 0 || h <= 0) {
        w = 1920;
        h = 1080;
      }
      double factor = std::min(174. / w, 99. / h);
      double scale = std::min(w / 480., h / 272.);
      if (display.mode == "integer")
        scale = std::max(1., std::floor(scale));
      dst.w = int(factor * (display.mode == "stretch" ? w : 480 * scale));
      dst.h = int(factor * (display.mode == "stretch" ? h : 272 * scale));
      if (cursor == 4 && !fullscreen()) {
        dst.w = 126;
        dst.h = 71;
      }
      dst.x = 361 - dst.w / 2;
      dst.y = 161 - dst.h / 2;
      info = cursor == 4 ? (fullscreen() ? "FULLSCREEN" : "WINDOWED")
                         : display.mode;
      hint = cursor == 4 ? "SESSION ONLY" : "MONITOR FIT EXAMPLE";
      framePicture(frozen);
    } else {
      info = filterIndex == 2 ? "SHARP BILINEAR + SCANLINES"
                              : filterNames[filterIndex];
      hint = "SMOOTHING " + std::to_string(smoothingPercent) + "% / DETAIL";
      // Render a magnified crop through the actual presentation shader.
      if (!frozen.pixels.empty() && SDL_GL_MakeCurrent(window, nullptr) == 0 &&
          SDL_GL_MakeCurrent(window, context) == 0 &&
          previewFilter.draw(nullptr, frozen, 1440, 816)) {
        framePicture(previewFilter.frame);
        // Map the LCD mask to physical pixels, even in a fractional viewport.
        const auto physical = screenRect(dst.x, dst.y, dst.w, dst.h);
        const int cw = std::clamp(physical.w, 1, 1440);
        const int ch = std::clamp(physical.h, 1, 816);
        crop = {(1440 - cw) / 2, (816 - ch) / 2, cw, ch};
        detail = true;
      } else
        framePicture(frozen);
    }
  } else {
    framePicture(frozen);
    if (page == Page::Saves) {
      info = "NEW SAVE STATE";
      hint = "CAPTURE THIS FRAME";
    }
  }
  for (int i = 0; i < 5; i++)
    box(265 - i, 97 + i, 192 + i * 2, 127 - i * 2, 0x151311);
  box(270, 109, 182, 105, 0x8b7a61);
  box(271, 110, 180, 103, 0x020405);
  text(274, 100, shortName(heading, 28), ember);
  dst = screenRect(dst.x, dst.y, dst.w, dst.h);
  if (picture)
    SDL_RenderCopy(presentation_renderer, picture.get(),
                   detail ? &crop : nullptr, &dst);
  else
    text(332, 157, "NO PREVIEW", muted);
  text(274, 215, shortName(info, 29), phosphor);
  text(40, 215, shortName(hint, 33), muted);
}
void draw() {
  if (!redraw)
    return;
  redraw = false;
  auto *r = presentation_renderer;
  SDL_RenderSetIntegerScale(r, SDL_FALSE);
  SDL_RenderSetLogicalSize(r, 0, 0);
  SDL_RenderSetScale(r, 1, 1);
  SDL_RenderSetViewport(r, nullptr);
  int width{}, height{};
  if (SDL_GetRendererOutputSize(r, &width, &height) != 0 || width <= 0 ||
      height <= 0)
    return;
  double ratio = std::min(width / 480., height / 272.);
  int w = int(std::lround(480 * ratio)), h = int(std::lround(272 * ratio));
  viewport = {(width - w) / 2, (height - h) / 2, w, h};
  SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
  SDL_RenderClear(r);
  if (!shell)
    makeShell();
  if (shell)
    SDL_RenderCopy(r, shell.get(), nullptr, &viewport);
  const char *title = page == Page::Cheats ? "CHEATS" : page == Page::Exit ? "EXIT GAME" : page == Page::Home       ? "RENGOKU"
                      : page == Page::Graphics ? "GRAPHICS"
                      : page == Page::Audio    ? "AUDIO"
                      : page == Page::Confirm  ? "CONFIRM"
                                               : "SAVE STATES";
  text(43, 23, "A.D.A.M.   /   SYSTEM PAUSED", ember);
  text(42, 36, title, bone, 2);
  box(39, 55, 200, 1, 0x645947);
  box(39, 55, 68, 1, ember);
  auto list = rows();
  int first = std::clamp(cursor - 3, 0, std::max(0, int(list.size()) - 7));
  for (int i = first; i < std::min(first + 7, int(list.size())); i++) {
    int y = 65 + (i - first) * 21;
    bool selected = i == cursor;
    for (int j = 0; j < 18; j++) {
      int bevel = std::abs(9 - j);
      Uint32 c = selected ? (j == 0 || j == 17 ? 0xf2bd82
                             : j < 4           ? 0x8f4229
                             : j < 9           ? 0x70301f
                                               : 0x4d1b13)
                          : (j == 0    ? 0x605849
                             : j == 17 ? 0x362d26
                                       : 0x141411);
      box(33 + bevel / 2, y + j, 214 - bevel, 1, c);
    }
    box(36, y + 3, 2, 12, selected ? ember : 0x74644b);
    text(42, y + 5, selected ? ">" : " ", ember);
    text(51, y + 5, shortName(list[i], 30), selected ? 0xfff0d7 : bone);
    std::string value;
    if (page == Page::Graphics) {
      if (i == 0)
        value = std::to_string(candidateScale) + "X";
      if (i == 1)
        value = display.mode;
      if (i == 2)
        value = filterIndex == 2 ? "Sharp + lines" : filterNames[filterIndex];
      if (i == 3)
        value = std::to_string(smoothingPercent) + "%";
      if (i == 4)
        value = fullscreen() ? "ON" : "OFF";
    }
    if (page == Page::Cheats)
      value = ::rengoku::cheats::enabled(i) ? "ON" : "OFF";
    if (page == Page::Audio)
      value = i ? (playback_volume().load() ? "OFF" : "ON")
                : std::to_string(playback_volume().load()) + "%";
    if (!value.empty())
      text(233 - 6 * int(value.size()), y + 5, value,
           selected ? 0xffcf96 : phosphor);
  }
  if (page == Page::Confirm)
    text(40, 135, operation() + " THIS STATE?", ember);
  else if (page == Page::Graphics || page == Page::Audio)
    text(40, 199, "<  LEFT / RIGHT TO ADJUST  >", muted);
  else if (page == Page::Home)
    text(40, 214, "THE TOWER OF PURGATORY", muted);
  if (page == Page::Cheats) {
    text(40, 192, "ENTER / A  TOGGLE", ember);
    text(40, 204, cursor == ::rengoku::cheats::Overkill ? "FILLS ON A FINISHING HIT" :
                  cursor == ::rengoku::cheats::Cooldown ? "CLEARS HEAT AND OVERHEATING" : "SESSION ONLY", bone);
    text(40, 216, "SAVES KEEP CHANGED STATS", muted);
  } else if (page == Page::Exit) {
    text(40,125,"EXIT TO DESKTOP?",ember);
    text(40,141,"UNSAVED PROGRESS WILL BE LOST",bone);
  } else if (page != Page::Home && page != Page::Audio)
    pane();
  if (page == Page::Audio) {
    for (int i = 0; i < 10; i++) {
      box(40 + 20 * i, 131, 16, 9,
          i * 10 < playback_volume().load() ? ember : 0x42382f);
    }
    text(40, 215, "SESSION ONLY", muted);
  }
  box(39, 228, 400, 1, 0x605849);
  text(46, 235,
       status.empty() ? "UP/DOWN  MOVE     ENTER/A  SELECT     ESC/B  BACK"
                      : shortName(status, 62),
       status.empty() ? muted : ember);
  SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
  SDL_RenderPresent(r);
}
} // namespace terminal
