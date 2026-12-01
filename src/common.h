#pragma once
#include <QtNetwork/QtNetwork>
#include <QtWidgets/QtWidgets>
#include <functional>
inline const QString appName = QStringLiteral("风灵月影聚合器");
inline const QString official = QStringLiteral("https://flingtrainer.com/");
inline QString rootDir() { return QCoreApplication::applicationDirPath(); }
inline QString at(const QString &dir, const QString &name) { return QDir(dir).filePath(name); }
QByteArray readFile(const QString &path);
void writeFile(const QString &path, const QByteArray &bytes);
QString cleanPath(const QString &path);
bool safeRelative(const QString &name);
void checkTreePath(const QString &root, const QString &relative);
void pruneEmpty(const QString &root);
using Entry = QJsonObject;
inline QString field(const Entry &e, const QString &k) { return e.value(k).toString(); }
inline bool configured(const Entry &e) { return QFileInfo(field(e, "path")).isFile(); }
struct Library {
  QString dir, version = "1.0";
  QList<Entry> entries;
  QJsonObject aliases;
  explicit Library(QString dir = rootDir());
  void save();
  QList<int> search(QString text) const;
};
using Progress = std::function<void(qint64, qint64)>;
struct Package {
  QString name, url, page;
};
QString bestPage(const QString &html, const QString &keyword);
Package parsePackage(const QString &html, const QString &page);
Package resolveOfficialPackage(const Entry &entry, const std::function<QString(const QUrl &)> &readPage);
QString installPackage(const Entry &e, const QString &file, const QString &dest);
Entry downloadEntry(Entry entry, const QString &cache, const Progress &progress,
                    const std::function<void()> &onReceived = {});
QString prepareExecutable(Entry &entry);
QSet<QString> runningPaths(const QSet<QString> &wanted);
void stopExact(const QString &file);
int runMain(QApplication &app);
int setupUi(bool uninstall, const QString &bundle);
