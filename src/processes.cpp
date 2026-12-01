#include <windows.h>
#include <tlhelp32.h>
#include "common.h"

static QSet<QString> inspectProcesses(const QSet<QString> &wanted, bool terminate) {
  QSet<QString> seen, names;
  for (auto &p : wanted)
    names.insert(QFileInfo(p).fileName().toLower());
  if (names.isEmpty())
    return {};
  HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (snap == INVALID_HANDLE_VALUE)
    return {};
  PROCESSENTRY32W pe{sizeof(pe)};
  if (Process32FirstW(snap, &pe))
    do {
      if (!names.contains(QString::fromWCharArray(pe.szExeFile).toLower()))
        continue;
      HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION |
                                 (terminate ? (PROCESS_TERMINATE | SYNCHRONIZE) : 0),
                             FALSE, pe.th32ProcessID);
      if (!h)
        continue;
      wchar_t buf[32768];
      DWORD n = 32768;
      if (QueryFullProcessImageNameW(h, 0, buf, &n)) {
        auto path = cleanPath(QString::fromWCharArray(buf, n));
        if (wanted.contains(path)) {
          seen.insert(path);
          if (terminate && TerminateProcess(h, 0))
            WaitForSingleObject(h, 2500);
        }
      }
      CloseHandle(h);
    } while (Process32NextW(snap, &pe));
  CloseHandle(snap);
  return seen;
}
QSet<QString> runningPaths(const QSet<QString> &paths) { return inspectProcesses(paths, false); }
void stopExact(const QString &file) { inspectProcesses({cleanPath(file)}, true); }
