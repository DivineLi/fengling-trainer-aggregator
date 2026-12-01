#include <windows.h>
#include "common.h"
#include <QtCore/private/qzipreader_p.h>
namespace {
using Regex = QRegularExpression;
QString text(QString s) { return s.remove(Regex("<[^>]+>")).simplified(); }
QString match(const QString &s, const QString &pat) { return Regex(pat).match(s).captured(1); }
// SequenceMatcher's longest contiguous block, recursively split on each side.
int matches(QStringView a, QStringView b) {
  int n = 0, ai = 0, bi = 0;
  QVector<int> lengths(b.size() + 1);
  for (int i = 0; i < a.size(); ++i) {
    int previous = 0;
    for (int j = 0; j < b.size(); ++j) {
      int old = lengths[j + 1];
      lengths[j + 1] = a[i] == b[j] ? previous + 1 : 0;
      previous = old;
      if (lengths[j + 1] > n) {
        n = lengths[j + 1];
        ai = i + 1 - n;
        bi = j + 1 - n;
      }
    }
  }
  return n ? n + matches(a.first(ai), b.first(bi)) + matches(a.sliced(ai + n), b.sliced(bi + n))
           : 0;
}
QString errorText(int status, QNetworkReply::NetworkError err) {
  if (status == 404)
    return "该修改器可能已被官网下架或删除";
  if (status == 403 || status == 429)
    return "官网暂时拒绝了请求（访问太频繁或被限制），请稍后再试";
  if (status >= 500)
    return "官网服务器暂时不可用，请稍后重试";
  if (status >= 400)
    return QString("官网返回错误（%1），请稍后重试").arg(status);
  if (err == QNetworkReply::TimeoutError || err == QNetworkReply::OperationCanceledError)
    return "连接官网超时，请检查网络或稍后重试";
  if (err == QNetworkReply::HostNotFoundError)
    return "网络连接失败：无法访问官网，请检查网络连接";
  if (err == QNetworkReply::ConnectionRefusedError)
    return "官网拒绝了连接，请稍后重试";
  if (err == QNetworkReply::RemoteHostClosedError)
    return "网络连接被中断，请重试";
  return "网络连接失败，请检查网络后重试";
}
QByteArray fetch(QNetworkAccessManager &net, const QUrl &url, int timeout, QIODevice *out = nullptr,
                 const Progress &progress = {}, const QString &referer = {}) {
  if (!url.isValid() || (url.scheme() != "https" && url.scheme() != "http"))
    throw QString("无效的下载地址");
  QNetworkRequest req(url);
  req.setTransferTimeout(timeout);
  req.setRawHeader("User-Agent",
                   "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, "
                   "like Gecko) Chrome/120.0 Safari/537.36");
  req.setRawHeader("Accept-Language", "zh-CN,zh;q=0.9,en;q=0.8");
  if (!referer.isEmpty())
    req.setRawHeader("Referer", referer.toUtf8());
  QScopedPointer<QNetworkReply> owner(net.get(req));
  auto *reply = owner.data();
  QEventLoop loop;
  QByteArray body;
  bool failed = false;
  qint64 count = 0;
  QElapsedTimer cadence;
  auto report = [&](bool force) {
    if (!progress || (!force && cadence.isValid() && cadence.elapsed() < 80))
      return;
    auto length = reply->header(QNetworkRequest::ContentLengthHeader);
    // Compressed wire length is not the number of decoded bytes written to disk.
    auto total = length.isValid() && !reply->attribute(QNetworkRequest::OriginalContentLengthAttribute).isValid()
                     ? length.toLongLong() : -1;
    progress(count, total >= count ? total : -1);
    cadence.start();
  };
  auto drain = [&] {
    if (!reply->isOpen())
      return;
    auto chunk = reply->readAll();
    count += chunk.size();
    if (count > (out ? 512ll : 16ll) * 1024 * 1024 || (out && out->write(chunk) != chunk.size())) {
      failed = true;
      reply->abort();
      return;
    }
    if (!out)
      body += chunk;
    else if (!chunk.isEmpty())
      report(false);
  };
  QObject::connect(reply, &QNetworkReply::readyRead, &loop, drain);
  QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
  if (!reply->isFinished())
    loop.exec();
  drain();
  if (failed)
    throw QString("下载内容过大或磁盘写入失败");
  if (reply->error() != QNetworkReply::NoError)
    throw errorText(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(),
                    reply->error());
  report(true);
  return body;
}
QByteArray magic(const QString &path) {
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly))
    throw QString("读取文件失败：%1").arg(f.errorString());
  return f.read(2);
}
} // namespace
QString bestPage(const QString &html, const QString &keyword) {
  static const Regex rows(
      R"re(<h2[^>]*>\s*<a[^>]+href="(https://flingtrainer\.com/trainer/[^"]+)"[^>]*>(.*?)</a>)re",
      Regex::DotMatchesEverythingOption);
  QString key = keyword.toLower().trimmed(), url;
  double high = -10;
  QSet<QString> seen;
  QStringList extras{"dlc",
                     "expansion",
                     "shadow of the erdtree",
                     "phantom liberty",
                     "blood and wine",
                     "hearts of stone"};
  for (auto m : rows.globalMatch(html)) {
    auto link = m.captured(1), title = text(m.captured(2)).toLower();
    if (seen.contains(link) || title.isEmpty())
      continue;
    seen.insert(link);
    double score = 2. * matches(key, title) / (key.size() + title.size());
    if (!key.isEmpty() && title.contains(key))
      score += .35;
    if (QString(title).remove("trainer").trimmed() == key)
      score += .8;
    auto has = [&](const QString &t) {
      return std::any_of(extras.begin(), extras.end(),
                         [&](const auto &word) { return t.contains(word); });
    };
    if (has(title) && !has(key))
      score -= .5;
    if (score > high) {
      high = score;
      url = link;
    }
  }
  return url;
}
Package parsePackage(const QString &html, const QString &page) {
  static const Regex rows("<tr[^>]*>(.*?)</tr>",
                          Regex::CaseInsensitiveOption | Regex::DotMatchesEverythingOption);
  const QString link = R"re(href="(https://flingtrainer\.com/downloads/[^"]+)")re";
  Package best;
  QDateTime newest;
  for (auto m : rows.globalMatch(html)) {
    auto row = m.captured(1), url = match(row, link);
    if (url.isEmpty())
      continue;
    auto name = match(row, R"re(title="([^"]*)")re");
    name = text(name.isEmpty() ? row : name);
    if (name.isEmpty())
      continue;
    auto date = QDateTime::fromString(
        text(match(row, R"re(class="attachment-date"[^>]*>\s*([^<]+))re")), "yyyy-MM-dd HH:mm");
    if (best.url.isEmpty() || (date.isValid() && (!newest.isValid() || date > newest))) {
      best = {name, url, page};
      newest = date;
    }
  }
  if (!best.url.isEmpty())
    return best;
  auto m = Regex(link + "[^>]*>([^<]{3,200})</a>").match(html);
  if (m.hasMatch())
    return {text(m.captured(2)), m.captured(1), page};
  auto url = match(html, R"re(href="(https://flingtrainer\.com/download\.php[^"]+)")re");
  return {"trainer-auto", url, page};
}
Package resolveOfficialPackage(const Entry &entry, const std::function<QString(const QUrl &)> &readPage) {
  QString page = field(entry, "official_url");
  if (page.isEmpty() || page == official) {
    auto keyword = field(entry, "en_name");
    if (keyword.isEmpty())
      keyword = field(entry, "game");
    const QUrl search(official + "?s=" + QUrl::toPercentEncoding(keyword));
    page = bestPage(readPage(search), keyword);
    if (page.isEmpty())
      throw QString("官网没有搜到「%1」的修改器，可能已下架、改名或名称有误").arg(keyword);
  }
  static const Regex detailPage(R"(^https://flingtrainer\.com/trainer/[a-z0-9-]+/$)");
  if (!detailPage.match(page).hasMatch())
    throw QString("该游戏的官网详情页地址无效");
  auto package = parsePackage(readPage(QUrl(page)), page);
  if (package.url.isEmpty())
    throw QString("该游戏的官网详情页暂未提供可用的下载文件");
  return package;
}
QString installPackage(const Entry &e, const QString &file, const QString &dest) {
  QZipReader zip(file);
  if (!zip.isReadable())
    throw QString("解压失败：无法读取压缩包");
  QString selected;
  qint64 highest = -1, total = 0;
  auto files = zip.fileInfoList();
  if (files.size() > 8192)
    throw QString("压缩包文件过多");
  for (auto &f : files) {
    QString rel = QDir::fromNativeSeparators(f.filePath);
    if (rel.endsWith('/'))
      rel.chop(1);
    checkTreePath(dest, rel);
    if (f.isSymLink || f.size < 0 || f.size > 512ll * 1024 * 1024 ||
        (total += f.size) > 1024ll * 1024 * 1024)
      throw QString("解压失败：压缩包内容异常");
  }
  QTemporaryDir stage(at(dest, ".unpack-XXXXXX"));
  if (!stage.isValid())
    throw QString("无法创建解压目录");
  QStringList extracted;
  for (auto &f : files) {
    if (!f.isFile)
      continue;
    auto rel = QDir::fromNativeSeparators(f.filePath);
    auto p = at(stage.path(), rel);
    QDir().mkpath(QFileInfo(p).absolutePath());
    auto data = zip.fileData(f.filePath);
    if (zip.status() != QZipReader::NoError || data.size() != f.size)
      throw QString("解压失败：压缩包损坏");
    writeFile(p, data);
    extracted.append(rel);
    QFileInfo info(p);
    if (info.suffix().compare("exe", Qt::CaseInsensitive) || !data.startsWith("MZ"))
      continue;
    auto stem = info.completeBaseName().toLower();
    qint64 score = f.size / 1024;
    for (auto k : {"en_name", "game"}) {
      auto key = field(e, k).toLower();
      if (!key.isEmpty() && (stem.contains(key) || key.contains(stem))) {
        score += 10000;
        break;
      }
    }
    if (score > highest) {
      highest = score;
      selected = rel;
    }
  }
  if (selected.isEmpty())
    throw QString("包里没有找到 exe");
  for (auto &rel : extracted) {
    auto p = at(dest, rel);
    QDir().mkpath(QFileInfo(p).absolutePath());
    // Stage and destination are on the same volume. Publish the validated file
    // without reading it back into memory or exposing a partially written file.
    const auto src = QDir::toNativeSeparators(at(stage.path(), rel)).toStdWString();
    const auto dst = QDir::toNativeSeparators(p).toStdWString();
    if (!MoveFileExW(src.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING))
      throw QString("无法保存解压文件：%1").arg(p);
  }
  return at(dest, selected);
}
Entry downloadEntry(Entry e, const QString &cache, const Progress &progress,
                    const std::function<void()> &onReceived) {
  QString id = field(e, "id");
  if (id.contains('/'))
    throw QString("无效的条目编号");
  checkTreePath(cache, id);
  QString dest = at(cache, id);
  if (!QDir().mkpath(dest))
    throw QString("无法创建下载目录");
  QNetworkAccessManager net;
  Package pkg;
  bool catalog = !field(e, "catalog_url").isEmpty();
  if (catalog) {
    pkg.url = field(e, "catalog_url");
    pkg.name = QUrl(pkg.url).fileName();
  } else {
    pkg = resolveOfficialPackage(e, [&](const QUrl &url) {
      return QString::fromUtf8(fetch(net, url, 15000));
    });
  }
  QTemporaryFile tmp(at(dest, ".download-XXXXXX"));
  if (!tmp.open())
    throw QString("无法创建下载文件");
  fetch(net, QUrl(pkg.url), catalog ? 30000 : 60000, &tmp, progress, pkg.page);
  if (!tmp.flush())
    throw QString("无法写入下载文件：%1").arg(tmp.errorString());
  tmp.close();
  if (onReceived)
    onReceived();
  if (!catalog && tmp.size() < 10000)
    throw QString("下载内容异常（文件过小），可能被官网拦截");
  auto type = magic(tmp.fileName());
  QString path;
  if (type == "MZ") {
    auto name = QString(pkg.name)
                    .replace(QRegularExpression(R"re([\\/:*?"<>|]+)re"), "_")
                    .trimmed()
                    .left(120);
    if (name.isEmpty())
      name = id;
    if (!catalog || !name.endsWith(".exe", Qt::CaseInsensitive))
      name += ".exe";
    checkTreePath(dest, name);
    path = at(dest, name);
    if (!tmp.renameOverwrite(path))
      throw QString("无法保存下载文件：%1\n%2").arg(path, tmp.errorString());
    tmp.setAutoRemove(false);
  } else if (type == "PK")
    path = installPackage(e, tmp.fileName(), dest);
  else
    throw QString("下载内容不是有效的修改器文件，请稍后重试");
  e["path"] = QDir::toNativeSeparators(path);
  if (!catalog)
    e["version"] = pkg.name;
  return e;
}
QString prepareExecutable(Entry &e) {
  auto p = field(e, "path");
  if (!QFileInfo(p).isFile())
    throw QString("文件不存在，请重新下载");
  auto sig = magic(p);
  if (sig == "MZ")
    return p;
  if (sig != "PK")
    throw QString("文件格式异常，请重新下载");
  auto path = installPackage(e, p, QFileInfo(p).absolutePath());
  e["path"] = QDir::toNativeSeparators(path);
  if (cleanPath(p) != cleanPath(path))
    QFile::remove(p);
  return path;
}
