#include "audio_engine.hpp"
#include "host.hpp"

#include <SDL2/SDL.h>

#include <chrono>
#include <mutex>

namespace refract::host {
namespace {
AudioEngine engine;
SDL_AudioDeviceID device{};
std::mutex audio_mutex;

void audio_callback(void *, Uint8 *stream, int length) {
  if (length <= 0)
    return;
  auto *samples = reinterpret_cast<std::int16_t *>(stream);
  const auto frames =
      static_cast<std::uint32_t>(length / (2 * sizeof(std::int16_t)));
  engine.consume(samples, frames);
}

bool ensure_audio() {
  std::lock_guard lock(audio_mutex);
  if (device != 0)
    return true;
  SDL_AudioSpec wanted{};
  wanted.freq = static_cast<int>(audio_master_clock_sample_rate);
  wanted.format = AUDIO_S16SYS;
  wanted.channels = 2;
  wanted.samples = 512;
  wanted.callback = audio_callback;
  device = SDL_OpenAudioDevice(nullptr, 0, &wanted, nullptr, 0);
  if (device == 0)
    return false;
  SDL_PauseAudioDevice(device, 0);
  return true;
}
} // namespace

bool submit_audio(const std::int16_t *samples, std::uint32_t frames,
                  std::uint32_t channel, bool blocking,
                  std::uint32_t sample_rate) {
  if (samples == nullptr || frames == 0 ||
      sample_rate != audio_master_clock_sample_rate ||
      channel >= AudioEngine::channel_count || !ensure_audio())
    return false;
  set_audio_queue_callbacks(
      [](std::uint32_t c) { return engine.queued_frames(c); },
      [](std::uint32_t c) { engine.reset_channel(c); });
  set_audio_telemetry_callback([] { return engine.telemetry(); });
  set_audio_clock_frames_callback([] { return engine.clock_frames(); });
  const auto timeout = std::chrono::microseconds(
      audio_callback_timeout_microseconds(frames, sample_rate));
  return engine.submit(samples, frames, channel, blocking, timeout) ==
         AudioEngine::SubmitResult::submitted;
}

void shutdown_audio() {
  std::lock_guard lock(audio_mutex);
  engine.reset();
  if (device != 0) {
    SDL_CloseAudioDevice(device);
    device = 0;
  }
}
} // namespace refract::host
