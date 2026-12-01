#include <windows.h>
#include "../src/widgets.h"
#include <iostream>
namespace {
void ensure(bool success, const QString &what) {
  if (!success)
    throw what;
}
void snap(QWidget *w, QString dir, QString name) {
  w->setAttribute(Qt::WA_DontShowOnScreen);
  w->show();
  qApp->processEvents();
  QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  qApp->processEvents();
  ensure(w->grab().save(at(dir, "原生-" + name + ".png")), "截图失败");
}
QPushButton *btn(QWidget *w, QString text) {
  for (auto b : w->findChildren<QPushButton *>())
    if (b->text() == text && b->isVisibleTo(w))
      return b;
  throw "未找到按钮：" + text;
}
void step(QWidget *w, QString text) {
  btn(w, text)->click();
  qApp->processEvents();
}
void checkSearch(const QString &out) {
  Library lib(out);
  auto expected = QJsonDocument::fromJson(readFile(at(out, "entries.json"))).array();
  QJsonArray actual;
  for (auto e : lib.entries)
    actual.append(e);
  ensure(expected.size() == 768 && actual == expected, "游戏条目与测试基准不一致");
  QSet<QString> pages;
  for (const auto &entry : lib.entries) {
    const auto page = field(entry, "official_url");
    int requests = 0;
    auto pkg = resolveOfficialPackage(entry, [&](const QUrl &url) -> QString {
      ensure(url.toString() == page && url.path().startsWith("/trainer/") && !url.hasQuery(),
             "内置下载必须直达本游戏的详情页：" + field(entry, "game"));
      ++requests;
      return QStringLiteral(R"(<a href="https://flingtrainer.com/downloads/example">Example</a>)");
    });
    ensure(requests == 1 && pkg.page == page && !pages.contains(page), "详情页须一对一绑定且仅读取一次");
    pages.insert(page);
  }
  auto searches = QJsonDocument::fromJson(readFile(at(out, "search.json"))).object();
  ensure(searches.size() > 125, "缺少搜索基准");
  for (auto it = searches.begin(); it != searches.end(); ++it) {
    QJsonArray a;
    for (auto i : lib.search(it.key()))
      a.append(lib.entries[i]["id"]);
    ensure(a == it.value().toArray(), "搜索结果：" + it.key());
  }
  QTemporaryDir data;
  auto e = lib.entries.front();
  auto file = at(data.path(), "我的修改器.exe");
  writeFile(file, "MZ");
  Entry old{{"id", "旧编号"},
            {"official_url", official},
            {"en_name", e["en_name"]},
            {"game", "旧名称"},
            {"path", file},
            {"version", "7.0"},
            {"note", "测试"},
            {"win_w", 390},
            {"win_h", 210},
            {"processes", QJsonArray{"example.exe"}}};
  writeFile(at(data.path(), "trainers.json"),
            QJsonDocument(Entry{{"trainers", QJsonArray{old}}}).toJson());
  Library legacy(data.path());
  ensure(legacy.entries.front()["id"] == e["id"] && legacy.entries.front()["path"] == file &&
             legacy.entries.front()["official_url"] == e["official_url"],
         "旧目录合并");
  legacy.save();
  ensure(Library(data.path()).entries == legacy.entries, "保存并重新读取");
}
void checkDownloads(const QString &out) {
  QString h =
      "<h2><a href=\"https://flingtrainer.com/trainer/dlc/\">Example Game DLC Trainer</a></h2><h2><a href=\"https://flingtrainer.com/trainer/base/\">Example Game Trainer</a></h2>";
  auto page = bestPage(h, "Example Game");
  ensure(page.endsWith("/base/"), "官网搜索排序");
  QString rows;
  for (int y : {2025, 2026, 2024})
    rows +=
        QString(
            "<tr><a href=\"https://flingtrainer.com/downloads/%1\" title=\"Name%1\">下载</a><span class=\"attachment-date\">%1-07-01 20:30</span></tr>")
            .arg(y);
  ensure(parsePackage(rows, page).name == "Name2026", "最新版本选择");
  Entry bound{{"official_url", page}};
  auto lookup = [&](const QUrl &url) {
    ensure(url.toString() == page, "刷新版本必须使用已绑定的详情页");
    return rows;
  };
  ensure(resolveOfficialPackage(bound, lookup).name == "Name2026", "已绑定条目选取最新附件");
  rows.replace("2024", "2027");
  ensure(resolveOfficialPackage(bound, lookup).name == "Name2027", "详情页发布新版本后使用新附件");
  QTemporaryDir d;
  Entry e{{"id", "example"}, {"game", "测试"}, {"en_name", "Example Game"}};
  QString exe = installPackage(e, at(out, "valid.zip"), d.path());
  ensure(readFile(exe).size() == 11002 &&
             readFile(at(d.path(), "Example Game/settings.ini")) == "keep",
         "压缩包解压及附属文件");
  QDir().mkpath(at(d.path(), "nested"));
  bool rejected = false;
  try {
    installPackage(e, at(out, "bad.zip"), at(d.path(), "nested"));
  } catch (const QString &) {
    rejected = true;
  }
  ensure(rejected && !QFile::exists(at(d.path(), "outside.exe")), "压缩包路径边界");
  QTcpServer server;
  ensure(server.listen(QHostAddress::LocalHost, 0), "本地下载测试服务");
  auto bytes = readFile(at(out, "valid.zip"));
  QObject::connect(&server, &QTcpServer::newConnection, &server, [&] {
    auto s = server.nextPendingConnection();
    QObject::connect(s, &QTcpSocket::readyRead, s, [&, s] {
      if (!s->canReadLine())
        return;
      s->readAll();
      s->write("HTTP/1.1 200 OK\r\nContent-Length: " + QByteArray::number(bytes.size()) +
               "\r\nConnection: close\r\n\r\n" + bytes);
      s->disconnectFromHost();
    });
  });
  e["catalog_url"] = QString("http://127.0.0.1:%1/example.zip").arg(server.serverPort());
  qint64 progress = 0;
  e = downloadEntry(e, d.path(), [&](auto n, auto) { progress = n; });
  ensure(progress == bytes.size() && configured(e), "本地完整下载");
  // A direct download replaces an existing file only after transfer completes.
  const auto archive = bytes;
  bytes = QByteArray("MZ") + QByteArray(12000, 'x');
  Entry direct{{"id", "direct"}, {"catalog_url", QString("http://127.0.0.1:%1/sample.exe").arg(server.serverPort())}};
  direct = downloadEntry(direct, d.path(), {});
  ensure(readFile(field(direct, "path")) == bytes, "可执行文件下载");
  bytes.append('y');
  direct = downloadEntry(direct, d.path(), {});
  ensure(readFile(field(direct, "path")) == bytes, "完整替换已有下载");
  auto previous = bytes;
  bytes = "invalid response";
  bool invalid = false;
  try { downloadEntry(direct, d.path(), {}); } catch (const QString &) { invalid = true; }
  ensure(invalid && readFile(field(direct, "path")) == previous, "失败后保留已有下载");
  bytes = previous + "retry";
  direct = downloadEntry(direct, d.path(), {});
  ensure(readFile(field(direct, "path")) == bytes, "失败后可重新下载");
  bytes = archive;
  writeFile(at(d.path(), "legacy.exe"), bytes);
  e["path"] = at(d.path(), "legacy.exe");
  ensure(prepareExecutable(e).endsWith("mod.exe"), "旧版伪装扩展名压缩包");
}
// Exercise real worker downloads and the visible card while running off-screen.
void checkCardProgress(bool known, const QString &out) {
  QTemporaryDir data;
  QTcpServer server;
  ensure(server.listen(QHostAddress::LocalHost), "进度测试服务");
  const QByteArray body = QByteArray("MZ") + QByteArray(96 * 1024 - 2, 'a');
  QObject::connect(&server, &QTcpServer::newConnection, &server, [&] {
    auto socket = server.nextPendingConnection();
    QObject::connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
      if (!socket->canReadLine() || socket->property("sent").toBool()) return;
      socket->setProperty("sent", true);
      socket->readAll();
      QByteArray header = "HTTP/1.1 200 OK\r\nConnection: close\r\n";
      if (known) header += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
      socket->write(header + "\r\n" + body.first(32768));
      QTimer::singleShot(320, socket, [&, socket] { socket->write(body.sliced(32768, 32768)); });
      QTimer::singleShot(740, socket, [&, socket] {
        socket->write(body.sliced(65536));
        socket->disconnectFromHost();
      });
    });
  });
  const auto id = QStringLiteral("audit-progress");
  const auto url = QString("http://127.0.0.1:%1/card.exe").arg(server.serverPort());
  Entry item{{"id", id}, {"en_name", id}, {"game", id}, {"catalog_url", url},
             {"path", at(data.path(), "absent.exe")}};
  writeFile(at(data.path(), "trainers.json"), QJsonDocument(Entry{{"trainers", QJsonArray{item}}}).toJson());
  writeFile(at(data.path(), "config.json"), "{\"disclaimer_ack\":true,\"download_ack\":true}");
  QScopedPointer<QWidget> w(createWindow(true, data.path()));
  w->show();
  w->findChild<QLineEdit *>("searchbig")->setText(id);
  qApp->processEvents();
  step(w.data(), "下载");
  QElapsedTimer clock;
  clock.start();
  QSet<QString> seen;
  bool finished = false;
  while (!finished && clock.elapsed() < 12000) {
    qApp->processEvents(QEventLoop::AllEvents, 30);
    for (auto l : w->findChildren<QLabel *>("transferLabel")) {
      if (!l->isVisibleTo(w.data())) continue;
      auto text = l->text();
      bool intermediate = known ? text == "下载 33%" || text == "下载 66%" : text.startsWith("已接收 ");
      if (intermediate) {
        const auto bar = l->parentWidget()->findChild<QProgressBar *>();
        ensure(bar && bar->isVisibleTo(w.data()) && (known ? bar->value() > 0 && bar->value() < 100 : bar->maximum() == 0), "可见进度条");
        if (seen.isEmpty()) snap(w.data(), out, known ? "下载百分比" : "下载字节数");
        seen.insert(text);
      }
    }
    for (auto b : w->findChildren<QPushButton *>())
      finished |= b->text() == "启动" && b->isVisibleTo(w.data());
    QThread::msleep(5);
  }
  ensure(finished && seen.size() >= 2 && readFile(at(data.path(), "trainers_cache/" + id + "/card.exe")) == body,
         "下载过程未展示两次真实进度或落盘不一致");
}
void checkLibraryOverflow() {
  QTemporaryDir data;
  writeFile(at(data.path(), "config.json"), "{\"disclaimer_ack\":true}");
  Library lib(data.path());
  for (int i = 0; i < 13; ++i) {
    auto file = at(data.path(), QString::number(i) + ".exe");
    writeFile(file, "test");
    lib.entries[i]["path"] = file;
  }
  lib.save();
  auto lastName = field(lib.entries[12], "game");
  QScopedPointer<QWidget> w(createWindow(true, data.path()));
  w->show();
  step(w.data(), "我的游戏库");
  bool lastReachable = false;
  for (auto b : w->findChildren<QPushButton *>()) {
    if (b->text() == "下一页" && b->isVisibleTo(w.data()) && b->isEnabled()) {
      b->click();
      break;
    }
  }
  qApp->processEvents();
  for (auto l : w->findChildren<QLabel *>("gname"))
    lastReachable |= l->isVisibleTo(w.data()) && l->toolTip() == lastName;
  bool closed = false;
  struct CloseProbe : QObject {
    bool &closed;
    explicit CloseProbe(bool &value) : closed(value) {}
    bool eventFilter(QObject *, QEvent *event) override {
      if (event->type() == QEvent::Close) closed = true;
      return false;
    }
  } probe(closed);
  w->installEventFilter(&probe);
  step(w.data(), "×");
  std::cout << "library item 13=" << lastReachable << ", no-tray close=" << closed << '\n';
  ensure(lastReachable && closed, "游戏库分页或无托盘关闭失败");
}
void checkWindow(const QString &out) {
  QTemporaryDir data;
  writeFile(at(data.path(), "config.json"), "{\"disclaimer_ack\":true}");
  qApp->setStyleSheet(styleResource("main"));
  QScopedPointer<QWidget> w(createWindow(true, data.path()));
  snap(w.data(), out, "首页");
  step(w.data(), "下一页");
  snap(w.data(), out, "第二页");
  auto edit = w->findChild<QLineEdit *>("searchbig");
  edit->setText("2077");
  snap(w.data(), out, "搜索");
  edit->clear();
  step(w.data(), "我的游戏库");
  snap(w.data(), out, "游戏库");
  QTimer::singleShot(0, [&] {
    auto d = qobject_cast<QDialog *>(qApp->activeModalWidget());
    snap(d, out, "关于");
    d->reject();
  });
  step(w.data(), "关于与版权");
  w->hide();
  writeFile(at(data.path(), "config.json"), "{}");
  QScopedPointer<QWidget> first(createWindow(true, data.path()));
  first->setAttribute(Qt::WA_DontShowOnScreen);
  first->show();
  QEventLoop wait;
  QTimer::singleShot(550, [&] {
    auto d = qobject_cast<QDialog *>(qApp->activeModalWidget());
    if (d) {
      snap(d, out, "首次声明");
      step(d, "我已知悉并同意");
    }
    wait.quit();
  });
  wait.exec();
  ensure(QJsonDocument::fromJson(readFile(at(data.path(), "config.json")))
             .object()["disclaimer_ack"]
             .toBool(),
         "首次确认");
}
void checkLifecycle(const QString &out) {
  QTemporaryDir d;
  QString cache = at(d.path(), "trainers_cache/fixture");
  QDir().mkpath(cache);
  QString exe = at(cache, "test-lifecycle.exe");
  ensure(QFile::copy(at(rootDir(), "harmless.exe"), exe), "测试子进程");
  Library lib(d.path());
  auto item = lib.entries.front();
  item["id"] = "fixture";
  item["en_name"] = "Synthetic Fixture";
  item["game"] = "测试游戏";
  item["path"] = exe;
  lib.entries.append(item);
  lib.save();
  writeFile(at(d.path(), "config.json"), "{\"disclaimer_ack\":true}");
  QScopedPointer<QWidget> w(createWindow(true, d.path()));
  w->setAttribute(Qt::WA_DontShowOnScreen);
  w->show();
  qApp->processEvents();
  step(w.data(), "我的游戏库");
  step(w.data(), "启动");
  bool hidden = false, restored = false;
  QElapsedTimer elapsed;
  elapsed.start();
  while (elapsed.elapsed() < 7500) {
    qApp->processEvents(QEventLoop::AllEvents, 50);
    if (!w->isVisible())
      hidden = true;
    if (hidden && w->isVisible()) {
      restored = true;
      break;
    }
    QThread::msleep(20);
  }
  ensure(hidden && restored, "启动自动隐藏、结束后恢复");
  QTimer::singleShot(0, [&] {
    auto dialog = qobject_cast<QDialog *>(qApp->activeModalWidget());
    snap(dialog, out, "确认");
    step(dialog, "是");
  });
  step(w.data(), "卸载");
  ensure(!QFile::exists(exe) && !QFileInfo(cache).exists(), "游戏库卸载条目");
}

} // namespace
int main(int argc, char **argv) {
  QApplication app(argc, argv);
  if (app.platformName() != "offscreen") return 3;
  app.setFont(QFont("Microsoft YaHei UI", 10));
  auto args = app.arguments();
  if (args.size() == 2 && args[1] == "--live") {
    try {
      QTemporaryDir d;
      Library lib(d.path());
      const auto item = std::find_if(lib.entries.cbegin(), lib.entries.cend(), [](const Entry &entry) {
        return field(entry, "id") == "hades";
      });
      ensure(item != lib.entries.cend() && field(*item, "official_url").endsWith("/trainer/hades-trainer/"),
             "官网实测需使用内置详情页");
      auto downloaded = downloadEntry(*item, d.path(), {});
      std::cout << field(downloaded, "version").toUtf8().constData() << " / "
                << QFileInfo(field(downloaded, "path")).size() << " bytes\n";
      return 0;
    } catch (const QString &msg) {
      std::cerr << msg.toUtf8().constData() << "\n";
      return 1;
    }
  }
  if (args.size() != 2)
    return 2;
  try {
    checkSearch(args[1]);
    checkDownloads(args[1]);
    checkLibraryOverflow();
    checkCardProgress(true, args[1]);
    checkCardProgress(false, args[1]);
    checkWindow(args[1]);
    checkLifecycle(args[1]);
    std::cout << "PASS catalog, search, legacy, network, package, UI\n";
    return 0;
  } catch (const QString &msg) {
    std::cerr << msg.toUtf8().constData() << '\n';
    return 1;
  }
}


