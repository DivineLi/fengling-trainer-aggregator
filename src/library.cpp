#include <windows.h>
#include "common.h"
#include <stdexcept>
#include <tlhelp32.h>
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
static QString normalized(QString s, bool chinese = true) {
  static const QRegularExpression both("[^a-z0-9一-鿿]"), eng("[^a-z0-9]");
  return s.toLower().remove(chinese ? both : eng);
}
static QString unescape(QString s) {
  if (!s.contains('&'))
    return s;
  static const QRegularExpression entity("&(?:#[xX]?[a-fA-F0-9]+|[a-zA-Z]+);");
  QString out;
  qsizetype end = 0;
  for (auto m : entity.globalMatch(s)) {
    out += s.mid(end, m.capturedStart() - end) +
           QTextDocumentFragment::fromHtml(m.captured()).toPlainText();
    end = m.capturedEnd();
  }
  return out + s.mid(end);
}
static Entry complete(Entry e) {
  const Entry defaults{{"en_name", ""},
                       {"author", "风灵月影 (FLiNG)"},
                       {"processes", QJsonArray()},
                       {"path", ""},
                       {"version", ""},
                       {"official_url", official},
                       {"note", ""},
                       {"builtin", true},
                       {"catalog_url", ""},
                       {"win_w", 0},
                       {"win_h", 0},
                       {"cover", ""}};
  for (auto it = defaults.begin(); it != defaults.end(); ++it)
    if (!e.contains(it.key()))
      e[it.key()] = it.value();
  return e;
}
Library::Library(QString base) : dir(base) {
  aliases = QJsonDocument::fromJson(readFile(":/aliases.json")).object();
  QHash<QString, int> ids, english;
  for (auto v : QJsonDocument::fromJson(readFile(":/games.json")).array()) {
    auto e = complete(v.toObject());
    for (auto key : {"game", "en_name"})
      e[key] = unescape(field(e, key));
    int i = ids.value(field(e, "id"), entries.size());
    ids[field(e, "id")] = i;
    if (i == entries.size())
      entries.append(e);
    else
      entries[i] = e;
    english[normalized(field(e, "en_name"), false)] = i;
  }
  auto data = QJsonDocument::fromJson(readFile(at(dir, "trainers.json"))).object();
  version = data.value("version").toString("1.0");
  for (auto v : data["trainers"].toArray()) {
    auto e = complete(v.toObject());
    int i = ids.value(field(e, "id"), english.value(normalized(field(e, "en_name"), false), -1));
    if (i < 0) {
      if (!field(e, "path").isEmpty()) {
        ids[field(e, "id")] = entries.size();
        entries.append(e);
      }
      continue;
    }
    auto &b = entries[i];
    for (auto k : {"version", "path"})
      if (!field(e, k).isEmpty())
        b[k] = e[k];
    if (field(b, "note").isEmpty())
      b["note"] = e["note"];
    auto procs = b["processes"].toArray();
    for (auto p : e["processes"].toArray())
      if (!procs.contains(p))
        procs.append(p);
    b["processes"] = procs;
    if (e["win_w"].toInt() && e["win_h"].toInt()) {
      b["win_w"] = e["win_w"];
      b["win_h"] = e["win_h"];
    }
  }
  // Capture the filesystem state once so the comparator stays stable.
  QSet<QString> ready;
  for (auto &e : entries)
    if (configured(e))
      ready.insert(field(e, "id"));
  std::stable_sort(entries.begin(), entries.end(), [&](const Entry &a, const Entry &b) {
    bool x = ready.contains(field(a, "id")), y = ready.contains(field(b, "id"));
    return x != y ? x : field(a, "game") < field(b, "game");
  });
}
void Library::save() {
  QJsonArray array;
  for (const auto &e : entries)
    array.append(e);
  auto data = QJsonDocument::fromJson(readFile(":/trainers.json")).object();
  data["version"] = version;
  data["trainers"] = array;
  writeFile(at(dir, "trainers.json"), QJsonDocument(data).toJson());
}
QList<int> Library::search(QString text) const {
  const auto kw = text.trimmed().toLower(), key = normalized(kw);
  QSet<QString> translated;
  if (!key.isEmpty())
    for (auto it = aliases.begin(); it != aliases.end(); ++it) {
      auto alias = normalized(it.key());
      if (!alias.isEmpty() && (alias.contains(key) || key.contains(alias)))
        translated.insert(normalized(it.value().toString()));
    }
  QList<int> hits;
  for (int i = 0; i < entries.size(); ++i) {
    auto &e = entries[i];
    auto en = field(e, "en_name").toLower();
    if (kw.isEmpty() || field(e, "game").contains(kw, Qt::CaseInsensitive) || en.contains(kw) ||
        (!key.isEmpty() && (normalized(en).contains(key) || translated.contains(normalized(en)))))
      hits.append(i);
  }
  return hits;
}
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
