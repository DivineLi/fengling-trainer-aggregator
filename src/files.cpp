#include <windows.h>
#include "common.h"

QByteArray readFile(const QString &path) {
  QFile f(path);
  return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
void writeFile(const QString &path, const QByteArray &bytes) {
  QSaveFile f(path);
  if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit())
    throw QString("写入失败：%1\n%2").arg(path, f.errorString());
}
QString cleanPath(const QString &p) {
  return p.isEmpty() ? QString() : QDir::cleanPath(QFileInfo(p).absoluteFilePath()).toCaseFolded();
}
bool safeRelative(const QString &p) {
  if (p.isEmpty() || QDir::isAbsolutePath(p) || p.contains('\\') || p.contains(':'))
    return false;
  static const QRegularExpression device(R"(^(con|prn|nul|aux|com[1-9¹²³]|lpt[1-9¹²³])(?:\.|$))",
                                         QRegularExpression::CaseInsensitiveOption);
  for (const auto &s : p.split('/'))
    if (s.isEmpty() || s.endsWith('.') || s.endsWith(' ') ||
        s.contains(QRegularExpression(R"([<>"|?*\x00-\x1f])")) || device.match(s).hasMatch())
      return false;
  return true;
}
void checkTreePath(const QString &root, const QString &rel) {
  if (!safeRelative(rel))
    throw QString("无效的文件路径：%1").arg(rel);
  QString p = root;
  auto rejectLink = [](QString p) {
    DWORD a = GetFileAttributesW(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(p).utf16()));
    if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_REPARSE_POINT))
      throw QString("路径包含链接：%1").arg(p);
  };
  for (QFileInfo f(root);;) {
    rejectLink(f.absoluteFilePath());
    auto parent = f.dir().absolutePath();
    if (cleanPath(parent) == cleanPath(f.absoluteFilePath()))
      break;
    f.setFile(parent);
  }
  for (const auto &part : rel.split('/')) {
    p = at(p, part);
    rejectLink(p);
  }
}
void pruneEmpty(const QString &root) {
  if (!QFileInfo(root).isDir())
    return;
  QDirIterator it(root, QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks,
                  QDirIterator::Subdirectories);
  QStringList dirs;
  while (it.hasNext())
    dirs.prepend(it.next());
  for (auto &d : dirs)
    QDir().rmdir(d);
}
