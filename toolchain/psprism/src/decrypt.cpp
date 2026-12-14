#include "decrypt.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <set>
#include <sstream>
#include <fstream>
#include <chrono>
#include <iterator>
#include <stdexcept>
#include <string_view>
#ifdef _WIN32
#include <process.h>
#endif


namespace psprecomp {
namespace {

std::vector<std::filesystem::path> decryptor_candidates() {
  std::vector<std::filesystem::path> result;
  if (const auto *configured = std::getenv("PSPRECOMP_PSPDECRYPT"); configured != nullptr && *configured != '\0') result.emplace_back(configured);
  if (const auto *path = std::getenv("PATH"); path != nullptr) {
#if defined(_WIN32)
    constexpr char separator = ';'; constexpr std::string_view name = "pspdecrypt.exe";
#else
    constexpr char separator = ':'; constexpr std::string_view name = "pspdecrypt";
#endif
    std::string_view remaining(path);
    while (true) { const auto end = remaining.find(separator); const auto directory = remaining.substr(0, end); if (!directory.empty()) result.emplace_back(std::filesystem::path(directory) / name); if (end == std::string_view::npos) break; remaining.remove_prefix(end + 1U); }
  }
  return result;
}
#ifndef _WIN32
std::string shell_quote(const std::string &value) {
  std::string result = "'";
  for (const char ch : value)
    result += ch == '\'' ? "'\\''" : std::string(1, ch);
  return result + "'";
}
#endif

int run_decryptor(const std::filesystem::path &tool,
                  const std::filesystem::path &input,
                  const std::filesystem::path &output) {
#ifdef _WIN32
  // The CRT joins the arguments into a command line without adding quotes.
  const auto executable = L'"' + tool.wstring() + L'"';
  const auto output_option = L"\"--outfile=" + output.wstring() + L'"';
  const auto input_option = L'"' + input.wstring() + L'"';
  const wchar_t *const arguments[]{
      executable.c_str(), output_option.c_str(), input_option.c_str(), nullptr};
  return _wspawnv(_P_WAIT, tool.c_str(), arguments) == 0 ? 0 : 1;
#else
  return std::system((shell_quote(tool.string()) + " --outfile=" +
                      shell_quote(output.string()) + " " +
                      shell_quote(input.string())).c_str());
#endif
}



} // namespace

bool is_elf_data(const std::vector<std::uint8_t> &data) noexcept {
  return data.size() >= 4U && data[0] == 0x7fU && data[1] == 'E' &&
         data[2] == 'L' && data[3] == 'F';
}

bool is_encrypted_psp_data(const std::vector<std::uint8_t> &data) noexcept {
  return data.size() >= 4U && data[0] == '~' && data[1] == 'P' &&
         data[2] == 'S' && data[3] == 'P';
}

DecryptedExecutable
decrypt_psp_executable(const std::vector<std::uint8_t> &encrypted) {
  if (!is_encrypted_psp_data(encrypted)) {
    throw std::runtime_error("input is not a ~PSP encrypted executable");
  }
  if (encrypted.size() > 0xffffffffULL) {
    throw std::runtime_error("encrypted PSP executable is too large");
  }

  std::error_code error;
  const auto base = std::filesystem::temp_directory_path(error);
  if (error) throw std::runtime_error("cannot locate a temporary directory for PSP decryption");
  const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
  const auto input_path = base / ("rengoku-psp-" + std::to_string(nonce) + ".prx");
  const auto output_path = base / ("rengoku-psp-" + std::to_string(nonce) + ".elf");
  struct TempFiles { std::filesystem::path a, b; ~TempFiles() { std::error_code ec; std::filesystem::remove(a, ec); std::filesystem::remove(b, ec); } } cleanup{input_path, output_path};
  { std::ofstream file(input_path, std::ios::binary); file.write(reinterpret_cast<const char *>(encrypted.data()), static_cast<std::streamsize>(encrypted.size())); if (!file) throw std::runtime_error("could not stage encrypted PSP executable for decryption"); }
  std::set<std::filesystem::path> attempted;
  for (auto candidate : decryptor_candidates()) {
    error.clear(); if (!std::filesystem::is_regular_file(candidate, error)) continue;
    candidate = std::filesystem::weakly_canonical(candidate, error); if (error || !attempted.insert(candidate).second) continue;
    std::filesystem::remove(output_path, error);
    if (run_decryptor(candidate, input_path, output_path) != 0) continue;
    std::ifstream file(output_path, std::ios::binary); if (!file) continue;
    std::vector<std::uint8_t> output((std::istreambuf_iterator<char>(file)), {}); if (output.empty()) continue;
    if (!is_elf_data(output)) { std::ostringstream message; message << "pspdecrypt produced a result that is not an ELF (magic"; for (std::size_t i=0;i<std::min<std::size_t>(4U,output.size());++i) message << ' ' << std::hex << static_cast<unsigned>(output[i]); message << "). Compressed PRX payloads are not supported yet."; throw std::runtime_error(message.str()); }
    return {std::move(output), "pspdecrypt"};
  }
  throw std::runtime_error("the ISO contains an encrypted ~PSP executable, but the bundled pspdecrypt tool could not decrypt it. Check the launcher build log and bundled tool.");
}

} // namespace psprecomp
