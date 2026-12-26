#include "core/core.h"

#include <chrono>
#include <cstdarg>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#else
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace core {

static auto g_start = std::chrono::steady_clock::now();

double now() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - g_start).count();
}

void log(const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  std::fprintf(stdout, "[%8.3f] ", now());
  std::vfprintf(stdout, fmt, ap);
  std::fputc('\n', stdout);
  std::fflush(stdout);
  va_end(ap);
}

void fatal(const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  std::fprintf(stderr, "BŁĄD KRYTYCZNY: ");
  std::vfprintf(stderr, fmt, ap);
  std::fputc('\n', stderr);
  va_end(ap);
#ifdef _WIN32   // program okienkowy nie ma konsoli – błąd trafia do dziennika i do okna
  char msg[1024];
  va_start(ap, fmt);
  std::vsnprintf(msg, sizeof(msg), fmt, ap);
  va_end(ap);
  log("BŁĄD KRYTYCZNY: %s", msg);
  wchar_t w[1024];
  if (MultiByteToWideChar(CP_UTF8, 0, msg, -1, w, 1024) > 0) MessageBoxW(nullptr, w, L"Operator", MB_OK | MB_ICONERROR);
#endif
  std::exit(1);
}

static fs::path exePath() {
#ifdef _WIN32
  wchar_t buf[4096];
  const DWORD n = GetModuleFileNameW(nullptr, buf, 4096);
  return n > 0 && n < 4096 ? fs::path(buf) : fs::path();
#else
  char buf[4096];
  const ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
  return n > 0 ? fs::path(std::string(buf, size_t(n))) : fs::path();
#endif
}

const std::string& userDir() {
  static const std::string dir = [] {
#ifdef _WIN32
    const wchar_t* a = _wgetenv(L"APPDATA");
    const fs::path p = (a ? fs::path(a) : fs::path(L".")) / L"Operator";
#else
    const char* h = std::getenv("HOME");
    const fs::path p = fs::path(h ? h : ".") / ".config/operator";
#endif
    std::error_code ec;
    fs::create_directories(p, ec);
    return p.string();
  }();
  return dir;
}

void startLog() {
#ifdef _WIN32
  if (GetFileType(GetStdHandle(STD_OUTPUT_HANDLE)) == FILE_TYPE_UNKNOWN && !std::freopen((userDir() + "/log.txt").c_str(), "w", stdout)) return;
#endif
}

bool restart(const std::vector<std::string>& args) {
#ifdef _WIN32
  auto wide = [](const std::string& s) {
    std::wstring w(size_t(std::max(MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0), 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), int(w.size()));
    return w;
  };
  auto quote = [](const std::wstring& s) {   // zasady cudzysłowów CommandLineToArgvW
    std::wstring o = L"\"";
    size_t bs = 0;
    for (wchar_t ch : s) {
      if (ch == L'\\') { bs++; continue; }
      o.append(ch == L'"' ? bs * 2 + 1 : bs, L'\\');
      bs = 0;
      o += ch;
    }
    o.append(bs * 2, L'\\');
    return o + L"\"";
  };
  const std::wstring exe = exePath().wstring();
  std::wstring cmd = quote(exe);
  for (auto& a : args) cmd += L" " + quote(wide(a));
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return false;
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return true;
#else
  const std::string exe = exePath().string();
  std::vector<char*> v{const_cast<char*>(exe.c_str())};
  for (auto& a : args) v.push_back(const_cast<char*>(a.c_str()));
  v.push_back(nullptr);
  execv("/proc/self/exe", v.data());
  std::perror("execv");
  return false;
#endif
}

const std::string& assetsDir() {
  static std::string dir = [] {
    std::vector<fs::path> candidates;
    if (const fs::path self = exePath(); !self.empty()) {
      const fs::path exe = self.parent_path();
      candidates.push_back(exe / "assets");
      candidates.push_back(exe / ".." / "assets");
    }
    candidates.push_back(fs::current_path() / "assets");
    for (auto& c : candidates) {
      std::error_code ec;
      if (fs::is_directory(c / "shaders", ec)) return fs::weakly_canonical(c).string();
    }
    fatal("Nie znaleziono katalogu assets/");
  }();
  return dir;
}

std::string asset(const std::string& rel) { return assetsDir() + "/" + rel; }

bool readFile(const std::string& path, std::string& out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  std::stringstream ss;
  ss << f.rdbuf();
  out = ss.str();
  return true;
}

bool readBinary(const std::string& path, std::vector<uint8_t>& out) {
  std::ifstream f(path, std::ios::binary | std::ios::ate);
  if (!f) return false;
  auto size = f.tellg();
  out.resize(size_t(size));
  f.seekg(0);
  f.read(reinterpret_cast<char*>(out.data()), size);
  return bool(f);
}

bool fileExists(const std::string& path) {
  std::error_code ec;
  return fs::exists(path, ec);
}

}  // namespace core
