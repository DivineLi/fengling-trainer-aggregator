// The same native stub packs a release during the build and opens the embedded
// files on the user's PC. It only needs the compression API shipped with
// Windows.
#include <windows.h>
#include <algorithm>
#include <compressapi.h>
#include <filesystem>
#include <fstream>
#include <shellapi.h>
#include <stdexcept>
#include <string>
#include <vector>
namespace fs = std::filesystem;
namespace {
using bytes = std::vector<char>;
constexpr char signature[] = "MODHUB6-PAYLOAD";
void require(bool b) {
  if (!b)
    throw std::runtime_error("bundle");
}
template <class T> void put(std::ostream &out, T n) {
  out.write(reinterpret_cast<const char *>(&n), sizeof n);
  require(out.good());
}
template <class T> T get(std::istream &in) {
  T n{};
  in.read(reinterpret_cast<char *>(&n), sizeof n);
  require(in.good());
  return n;
}
bytes block(std::istream &in, size_t n) {
  bytes b(n);
  if (n)
    in.read(b.data(), n);
  require(in.good());
  return b;
}
void pack(fs::path stub, fs::path dir, fs::path output) {
  std::ofstream out(output, std::ios::binary);
  std::ifstream base(stub, std::ios::binary);
  out << base.rdbuf();
  uint64_t offset = out.tellp();
  std::vector<fs::path> files;
  for (auto &item : fs::recursive_directory_iterator(dir))
    if (item.is_regular_file())
      files.push_back(fs::relative(item.path(), dir));
  std::sort(files.begin(), files.end());
  put(out, uint32_t(files.size()));
  COMPRESSOR_HANDLE encoder{};
  require(CreateCompressor(COMPRESS_ALGORITHM_MSZIP, nullptr, &encoder));
  for (auto &rel : files) {
    auto s = rel.generic_u8string();
    put(out, uint32_t(s.size()));
    out.write(s.data(), s.size());
    std::ifstream in(dir / rel, std::ios::binary);
    auto raw = block(in, fs::file_size(dir / rel));
    SIZE_T length = 0;
    Compress(encoder, raw.data(), raw.size(), nullptr, 0, &length);
    bytes compressed(length);
    if (!raw.empty())
      require(Compress(encoder, raw.data(), raw.size(), compressed.data(), length, &length));
    put(out, uint64_t(raw.size()));
    put(out, uint64_t(length));
    out.write(compressed.data(), length);
  }
  CloseCompressor(encoder);
  out.write(signature, sizeof signature);
  put(out, offset);
}
void unpack(fs::path self, fs::path dir) {
  std::ifstream in(self, std::ios::binary);
  in.seekg(-std::streamoff(sizeof(signature) + 8), std::ios::end);
  auto sig = block(in, sizeof signature);
  require(!memcmp(sig.data(), signature, sizeof signature));
  auto offset = get<uint64_t>(in);
  in.seekg(offset);
  auto count = get<uint32_t>(in);
  require(count > 0 && count < 5000);
  DECOMPRESSOR_HANDLE dec{};
  require(CreateDecompressor(COMPRESS_ALGORITHM_MSZIP, nullptr, &dec));
  for (unsigned i = 0; i < count; ++i) {
    auto n = get<uint32_t>(in);
    require(n > 0 && n < 4096);
    auto name = block(in, n);
    std::string utf8(name.begin(), name.end());
    require(utf8.find_first_of(":\\") == std::string::npos && utf8.find('\0') == std::string::npos);
    auto rel = fs::u8path(utf8);
    require(!rel.has_root_path());
    for (auto &part : rel)
      require(part != L".." && part != L"." && !part.empty());
    auto raw = get<uint64_t>(in), compressed = get<uint64_t>(in);
    require(raw < 256ull * 1024 * 1024 && compressed < 256ull * 1024 * 1024);
    auto b = block(in, compressed);
    bytes data(raw);
    SIZE_T length = 0;
    if (raw)
      require(Decompress(dec, b.data(), b.size(), data.data(), data.size(), &length) &&
              length == raw);
    auto path = dir / rel;
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out.write(data.data(), data.size());
    require(out.good());
  }
  CloseDecompressor(dec);
}
std::wstring quote(const fs::path &p) { return L"\"" + p.wstring() + L"\""; }
DWORD spawn(fs::path exe, std::wstring args, bool wait, fs::path cwd) {
  STARTUPINFOW s{sizeof(s)};
  PROCESS_INFORMATION p{};
  auto cmd = quote(exe) + L" " + args;
  require(CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                         nullptr, cwd.c_str(), &s, &p));
  CloseHandle(p.hThread);
  DWORD code = 0;
  if (wait) {
    WaitForSingleObject(p.hProcess, INFINITE);
    GetExitCodeProcess(p.hProcess, &code);
  }
  CloseHandle(p.hProcess);
  return code;
}
void removeSelfAfterExit(fs::path self) {
  require(_wcsicmp(self.filename().c_str(), L"uninstaller.exe") == 0);
  wchar_t sys[MAX_PATH];
  require(GetSystemDirectoryW(sys, MAX_PATH) > 0);
  SetEnvironmentVariableW(L"MODHUB_UNINSTALL_FILE", self.c_str());
  SetEnvironmentVariableW(L"MODHUB_UNINSTALL_PID", std::to_wstring(GetCurrentProcessId()).c_str());
  auto ps = fs::path(sys) / L"WindowsPowerShell/v1.0/powershell.exe";
  spawn(ps,
        L"-NoProfile -NonInteractive -WindowStyle Hidden -Command \"Wait-Process "
        L"-Id ([int]$env:MODHUB_UNINSTALL_PID) -ErrorAction SilentlyContinue; "
        L"$p=$env:MODHUB_UNINSTALL_FILE; [IO.File]::Delete($p); try "
        L"{[IO.Directory]::Delete([IO.Path]::GetDirectoryName($p),$false)} catch "
        L"{}\"",
        false, fs::temp_directory_path());
}
} // namespace
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
  int argc = 0;
  auto argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  fs::path temp;
  try {
    wchar_t module[32768];
    require(GetModuleFileNameW(nullptr, module, 32768) > 0);
    fs::path self = module;
    if (argc == 4 && std::wstring(argv[1]) == L"--pack") {
      pack(self, argv[2], argv[3]);
      return 0;
    }
    auto root = fs::temp_directory_path();
    GUID uuid;
    require(SUCCEEDED(CoCreateGuid(&uuid)));
    wchar_t id[48];
    StringFromGUID2(uuid, id, 48);
    auto candidate = root / (std::wstring(L"ModHub-") + id);
    require(fs::create_directory(candidate));
    temp = candidate;
    unpack(self, temp);
    bool uninstall = _wcsicmp(self.filename().c_str(), L"uninstaller.exe") == 0;
    auto result = spawn(temp / L"风灵月影聚合器.exe",
                        (uninstall ? L"--uninstall " : L"--install ") + quote(self), true, temp);
    fs::remove_all(temp);
    if (result == 23 && uninstall)
      removeSelfAfterExit(self);
    return result == 23 ? 0 : result;
  } catch (...) {
    if (!temp.empty()) {
      std::error_code ec;
      fs::remove_all(temp, ec);
    }
    if (argc == 4 && std::wstring(argv[1]) == L"--pack")
      return 1;
    MessageBoxW(nullptr, L"无法读取或启动安装文件，请确认文件完整且临时目录可写。",
                L"风灵月影聚合器", MB_ICONERROR);
    return 1;
  }
}
