#include <windows.h>
#include "widgets.h"
#include <QtConcurrent/QtConcurrentRun>
#include <windowsx.h>
namespace {
const QString fontName = "Microsoft YaHei UI";
const QString header = "color:#f5f2ff; font-size:18px; font-weight:700;",
              section = "color:#f5f2ff; font-size:15px; font-weight:700;",
              body = "color:#d8d0e8; font-size:13px;";
class DarkDialog : public QDialog {
  QPushButton *cross;
  std::optional<QPoint> fixed;

public:
  DarkDialog(QWidget *p, QString title) : QDialog(p) {
    setWindowFlag(Qt::FramelessWindowHint);
    setWindowFlag(Qt::MSWindowsFixedSizeDialogHint);
    setWindowTitle(title);
    setStyleSheet(styleResource("main"));
    cross = button("×", "winclose", true);
    cross->setParent(this);
    cross->setFixedSize(28, 24);
    cross->setToolTip("关闭");
    connect(cross, &QPushButton::clicked, this, &QDialog::reject);
    cross->show();
  }
  void showEvent(QShowEvent *e) override {
    QDialog::showEvent(e);
    cross->move(width() - 34, 6);
    cross->raise();
    if (!fixed)
      fixed = (parentWidget() ? parentWidget()->frameGeometry() : screen()->availableGeometry())
                  .center() -
              rect().center();
    move(*fixed);
  }
  void moveEvent(QMoveEvent *e) override {
    QDialog::moveEvent(e);
    if (fixed && pos() != *fixed)
      QTimer::singleShot(0, this, [this] { move(*fixed); });
  }
  void resizeEvent(QResizeEvent *e) override {
    QDialog::resizeEvent(e);
    cross->move(width() - 34, 6);
  }
};
void choice(QHBoxLayout *row, QDialog *d, QString caption, QString name, bool accept) {
  auto b = button(caption, name);
  row->addWidget(b);
  QObject::connect(b, &QPushButton::clicked, d, accept ? &QDialog::accept : &QDialog::reject);
}
bool message(QWidget *parent, QString title, QString text, bool yesNo = false) {
  DarkDialog d(parent, title);
  int lines = 0;
  for (auto &s : text.split('\n'))
    lines += qMax(1, int((s.size() + 31) / 32));
  d.resize(480, qBound(180, 118 + lines * 22, 460));
  d.setMinimumSize(360, 160);
  auto v = column(&d, 24, 24, 24, 18, 16);
  v->addWidget(styled(title, "color:#f5f2ff; font-size:16px; font-weight:700;"));
  v->addWidget(styled(text, "color:#f5f2ff; font-size:13px;", true), 1);
  auto row = new QHBoxLayout;
  row->addStretch(1);
  if (yesNo)
    choice(row, &d, "否", "ghost", false);
  choice(row, &d, yesNo ? "是" : "知道了", "primary", true);
  for (int i = 1; i < row->count(); ++i) {
    row->itemAt(i)->widget()->setMinimumWidth(84);
    row->itemAt(i)->widget()->setCursor(Qt::PointingHandCursor);
  }
  v->addLayout(row);
  return d.exec() == QDialog::Accepted;
}
bool disclaimer(QWidget *p, bool first) {
  DarkDialog d(p, QString("声明与开源协议") + (first ? "　·　首次使用" : ""));
  d.resize(720, 520);
  auto v = column(&d, 24, 20, 24, 18, 12);
  v->addWidget(styled("使用前请阅读", header));
  v->addWidget(styled("本软件仅提供框架与启动能力，不包含任何修改器程序本体。",
                      "color:#cfc7e2; font-size:13px;"));
  auto box = new QTextBrowser;
  box->setOpenExternalLinks(true);
  box->setMarkdown(QString::fromUtf8(readFile(":/DISCLAIMER.md")).trimmed());
  v->addWidget(box, 1);
  auto row = new QHBoxLayout;
  row->addStretch(1);
  if (first)
    choice(row, &d, "退出", "ghost", false);
  choice(row, &d, "我已知悉并同意", "primary", true);
  v->addLayout(row);
  return d.exec() == QDialog::Accepted;
}
void about(QWidget *p) {
  DarkDialog d(p, "关于与版权");
  d.resize(680, 460);
  auto v = column(&d, 24, 20, 24, 18, 10);
  v->addWidget(styled("关于与版权", header));
  v->addWidget(styled("版权与声明", section));
  v->addWidget(styled("本软件仅提供框架与启动能力，不包含任何修改器程序本体。\n修改器由「风灵月"
                      "影 (FLiNG)」及相应权利人制作，著作权归原作者所有。\n游戏名称、Logo "
                      "与封面归各自权利人所有，本软件仅作条目识别展示。\n请通过官网获取：flingt"
                      "rainer.com　·　仅供单机个人使用，禁止商用。",
                      body, true));
  auto row = new QHBoxLayout;
  for (auto s : {"查看完整声明", "访问官网", "开源协议 LICENSE"}) {
    auto b = button(s, "ghost");
    row->addWidget(b);
    QObject::connect(b, &QPushButton::clicked, &d, [&, s = QString(s)] {
      if (s == "访问官网")
        QDesktopServices::openUrl(QUrl(official));
      else if (s.startsWith("开源") && QFile::exists(at(rootDir(), "LICENSE")))
        QDesktopServices::openUrl(QUrl::fromLocalFile(at(rootDir(), "LICENSE")));
      else
        disclaimer(&d, false);
    });
  }
  row->addStretch(1);
  v->addLayout(row);
  auto line = new QFrame;
  line->setFixedHeight(1);
  line->setStyleSheet("background:#2a2142;");
  v->addWidget(line);
  v->addWidget(styled("关于", section));
  v->addWidget(styled(appName + " v1.6.0　·　框架开源（PolyForm Noncommercial "
                                "1.0."
                                "0）\n本软件只负责下载、启动第三方修改器，不注"
                                "入、不修改游戏内存，不收集本机数据。",
                      body, true));
  v->addStretch(1);
  auto bottom = new QHBoxLayout;
  bottom->addStretch(1);
  choice(bottom, &d, "关闭", "primary", true);
  v->addLayout(bottom);
  d.exec();
}
class Cover : public QWidget {
public:
  QPixmap image;
  QSize minimumSizeHint() const override { return {0, 0}; }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    auto r = rect();
    p.fillRect(r, QColor("#150f24"));
    if (!image.isNull()) {
      auto pm = image.scaled(r.size(), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
      p.drawPixmap(qFloor((r.width() - pm.width()) / 2.), qFloor((r.height() - pm.height()) / 2.),
                   pm);
      return;
    }
    p.setFont(QFont(fontName, 26));
    p.setPen(QColor("#8b5cf6"));
    p.drawText(r.adjusted(0, -12, 0, -12), Qt::AlignCenter, "🕹");
    p.setFont(QFont(fontName, 11));
    p.setPen(QColor("#a99fc4"));
    p.drawText(r.adjusted(0, 18, 0, 18), Qt::AlignCenter, "暂无封面");
  }
};
struct Transfer {
  qint64 done = 0, total = -1;
  enum Phase { Connecting, Receiving, Saving } phase = Connecting;
};
QString receivedText(qint64 bytes) {
  if (bytes < 1024) return QString::number(bytes) + " 字节";
  if (bytes < 1024 * 1024) return QString::number(bytes / 1024.0, 'f', 1) + " 千字节";
  return QString::number(bytes / (1024.0 * 1024.0), 'f', 1) + " 兆字节";
}
class Card : public QFrame {
public:
  int index;
  Cover *cover;
  QPushButton *action, *remove;
  QStackedWidget *actionSlot;
  QLabel *transferLabel;
  QProgressBar *transferBar;
  Card(int i, const QString &game) : index(i) {
    setObjectName("gcard");
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setMinimumSize(150, 140);
    setCursor(Qt::PointingHandCursor);
    auto v = column(this, 10, 10, 10, 10, 7);
    cover = new Cover;
    cover->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    v->addWidget(cover, 1);
    auto name = label("", "gname");
    name->setAlignment(Qt::AlignCenter);
    name->setFixedHeight(20);
    name->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    name->setToolTip(game);
    name->setText(name->fontMetrics().elidedText(game, Qt::ElideRight, 180));
    v->addWidget(name);
    action = button("下载", "gbtn", true);
    action->setFixedHeight(30);
    actionSlot = new QStackedWidget;
    actionSlot->setFixedHeight(30);
    actionSlot->addWidget(action);
    auto transfer = new QWidget;
    auto box = column(transfer, 2, 0, 2, 1, 1);
    transferLabel = label("", "transferLabel");
    transferLabel->setAlignment(Qt::AlignCenter);
    transferBar = new QProgressBar;
    transferBar->setObjectName("transferBar");
    transferBar->setFixedHeight(5);
    transferBar->setTextVisible(false);
    box->addWidget(transferLabel);
    box->addWidget(transferBar);
    actionSlot->addWidget(transfer);
    v->addWidget(actionSlot);
    remove = button("卸载", "gdel", true);
    remove->setFixedHeight(24);
    remove->hide();
    v->addWidget(remove);
  }
};
void clearLayout(QLayout *layout) {
  while (auto item = layout->takeAt(0)) {
    if (auto w = item->widget()) {
      w->hide();
      w->deleteLater();
    }
    delete item;
  }
}
class Window : public QMainWindow {
  Library library;
  bool offline, autoHidden = false;
  QNetworkAccessManager network;
  QCache<QString, QPixmap> images{32 * 1024}; // 封面缓存，单位为千字节。
  QHash<QString, QList<QPointer<Cover>>> pending;
  QHash<int, Transfer> downloads;
  QSet<int> launching;
  QSet<QString> running;
  QList<int> items;
  int page = 0, libraryPage = 0;
  QGridLayout *allGrid, *libGrid;
  QHBoxLayout *pager, *libraryPager;
  QStackedWidget *stack;
  QLineEdit *search;
  QLabel *empty, *status, *notice = nullptr;
  QTimer noticeTimer, poll;
  QList<QPushButton *> tabs;
  QSystemTrayIcon *tray;
  QFrame *bar;
  std::optional<QPoint> drag;

public:
  Window(bool disconnected, QString dir) : library(dir), offline(disconnected) {
    setWindowTitle(appName);
    setWindowIcon(QIcon(":/logo.ico"));
    setWindowFlags(Qt::FramelessWindowHint | Qt::Window);
    resize(1200, 820);
    setMinimumSize(900, 620);
    pruneEmpty(at(dir, "trainers_cache"));
    auto root = new QWidget;
    root->setObjectName("root");
    setCentralWidget(root);
    auto v = column(root, 0, 0, 0, 0, 0);
    v->addWidget(nav());
    stack = new QStackedWidget;
    v->addWidget(stack, 1);
    stack->addWidget(makePage(false));
    stack->addWidget(makePage(true));
    notice = label("", "toast");
    notice->setParent(this);
    notice->setAlignment(Qt::AlignCenter);
    notice->setWordWrap(true);
    notice->setAttribute(Qt::WA_TransparentForMouseEvents);
    notice->hide();
    noticeTimer.setSingleShot(true);
    connect(&noticeTimer, &QTimer::timeout, notice, &QWidget::hide);
    setStyleSheet(styleResource("main"));
    snapshot();
    renderAll();
    renderLibrary();
    tray = new QSystemTrayIcon(windowIcon(), this);
    tray->setToolTip(appName);
    auto menu = new QMenu(this);
    menu->addAction("显示窗口", this, [this] { restore(); });
    menu->addSeparator();
    menu->addAction("退出", this, [this] {
      cleanup();
      tray->hide();
      qApp->quit();
    });
    tray->setContextMenu(menu);
    connect(tray, &QSystemTrayIcon::activated, this, [this](auto r) {
      if (r == QSystemTrayIcon::Trigger || r == QSystemTrayIcon::DoubleClick)
        restore();
    });
    if (!offline && QSystemTrayIcon::isSystemTrayAvailable())
      tray->show();
    connect(&poll, &QTimer::timeout, this, [this] { tick(); });
    poll.start(1500);
    move(screen()->availableGeometry().center() - rect().center());
    if (!config()["disclaimer_ack"].toBool())
      QTimer::singleShot(350, this, [this] {
        if (disclaimer(this, true))
          ack("disclaimer_ack");
        else {
          close();
          qApp->quit();
        }
      });
  }

private:
  QJsonObject config() {
    return QJsonDocument::fromJson(readFile(at(library.dir, "config.json"))).object();
  }
  bool ack(QString key) {
    try {
      auto cfg = config();
      cfg[key] = true;
      writeFile(at(library.dir, "config.json"), QJsonDocument(cfg).toJson());
      return true;
    } catch (const QString &err) {
      message(this, "无法保存配置", err);
      return false;
    }
  }
  QFrame *nav() {
    bar = new QFrame;
    bar->setObjectName("navbar");
    bar->setFixedHeight(52);
    bar->installEventFilter(this);
    auto row = new QHBoxLayout(bar);
    row->setContentsMargins(18, 6, 12, 6);
    row->setSpacing(8);
    auto icon = label("");
    icon->setFixedSize(28, 28);
    icon->setPixmap(
        windowIcon().pixmap(QSize(28, 28), devicePixelRatioF()));
    row->addWidget(icon);
    row->addWidget(styled(appName, "color:#f5f2ff; font-size:17px; font-weight:700;"));
    row->addStretch(1);
    for (auto title : {"首页", "我的游戏库"}) {
      auto b = button(title, "nav", true);
      int i = tabs.size();
      tabs.append(b);
      b->setCheckable(true);
      connect(b, &QPushButton::clicked, this, [this, i] {
        stack->setCurrentIndex(i);
        for (int j = 0; j < tabs.size(); ++j)
          tabs[j]->setChecked(i == j);
      });
      row->addWidget(b);
    }
    tabs[0]->setChecked(true);
    row->addStretch(1);
    status = label("", "hint");
    row->addWidget(status);
    auto gear = button("关于与版权", "ghost", true);
    connect(gear, &QPushButton::clicked, this, [this] { about(this); });
    row->addWidget(gear);
    for (auto title : {"—", "□", "×"}) {
      auto s = QString(title);
      auto b = button(s, s == "×" ? "winclose" : "winbtn", true);
      b->setFixedSize(30, 26);
      row->addWidget(b);
      connect(b, &QPushButton::clicked, this, [this, s] {
        if (s == "×") {
          if (tray->isVisible() && QSystemTrayIcon::isSystemTrayAvailable())
            hide();
          else
            close();
        }
        else if (s == "—")
          showMinimized();
        else if (isMaximized())
          showNormal();
        else
          showMaximized();
      });
    }
    return bar;
  }
  QWidget *makePage(bool lib) {
    auto w = new QWidget;
    auto v = column(w, 18, 14, 18, 10, 10);
    if (lib) {
      v->addWidget(label("我的游戏库", "gtitle"));
      empty = label("还没下载过修改器，去「首页」挑一个", "hint");
      empty->setAlignment(Qt::AlignCenter);
      v->addWidget(empty);
    } else {
      auto row = new QHBoxLayout;
      search = new QLineEdit;
      search->setObjectName("searchbig");
      search->setPlaceholderText("搜索游戏");
      search->setFixedHeight(38);
      row->addWidget(search);
      v->addLayout(row);
      connect(search, &QLineEdit::textChanged, this, [this] {
        page = 0;
        renderAll();
      });
    }
    auto host = new QWidget;
    auto grid = new QGridLayout(host);
    grid->setContentsMargins(16, 10, 16, 10);
    grid->setSpacing(14);
    for (int i = 0; i < 4; ++i) {
      grid->setColumnStretch(i, 1);
      if (i < 3)
        grid->setRowStretch(i, 1);
    }
    v->addWidget(host, 1);
    (lib ? libGrid : allGrid) = grid;
    auto &controls = lib ? libraryPager : pager;
    controls = new QHBoxLayout;
    controls->setSpacing(6);
    v->addLayout(controls);
    return w;
  }
  void loadCover(const QString &url, Cover *w) {
    if (offline || url.isEmpty())
      return;
    if (auto cached = images.object(url)) {
      w->image = *cached;
      return;
    }
    bool active = pending.contains(url);
    pending[url].append(w);
    if (active)
      return;
    QNetworkRequest request{QUrl(url)};
    request.setTransferTimeout(15000);
    auto reply = network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, url, reply] {
      auto waiters = pending.take(url);
      QPixmap pm;
      if (reply->error() == QNetworkReply::NoError && pm.loadFromData(reply->readAll())) {
        pm = pm.scaled(QSize(360, 540), Qt::KeepAspectRatio, Qt::SmoothTransformation);
        images.insert(url, new QPixmap(pm), qMax(1, pm.width() * pm.height() * 4 / 1024));
        for (auto w : waiters)
          if (w) {
            w->image = pm;
            w->update();
          }
      }
      reply->deleteLater();
    });
  }
  void state(Card *c) {
    int i = c->index;
    auto &e = library.entries[i];
    bool active = running.contains(cleanPath(field(e, "path"))), ready = configured(e);
    QString name = active || ready ? "gbtn2" : "gbtn";
    if (c->action->objectName() != name) {
      c->action->setObjectName(name);
      c->action->style()->unpolish(c->action);
      c->action->style()->polish(c->action);
    }
    auto it = downloads.constFind(i);
    c->actionSlot->setCurrentIndex(it == downloads.cend() ? 0 : 1);
    if (it == downloads.cend()) {
      c->action->setText(active ? "运行中" : ready ? "启动" : "下载");
      return;
    }
    const auto &t = it.value();
    bool known = t.total > 0;
    c->transferBar->setRange(0, (known || t.phase == Transfer::Saving) ? 100 : 0);
    auto received = receivedText(t.done);
    QString caption;
    if (t.phase == Transfer::Connecting) {
      caption = "正在连接…";
    } else if (t.phase == Transfer::Saving) {
      caption = "正在保存…";
      c->transferBar->setValue(100);
    } else if (known) {
      int pct = int(qBound(0LL, t.done * 100 / t.total, 100LL));
      c->transferBar->setValue(pct);
      caption = QString("下载 %1%").arg(pct);
    } else {
      caption = "已接收 " + received;
    }
    c->transferLabel->setText(caption);
    c->transferLabel->setToolTip(known ? received + " / " + receivedText(t.total) : caption);
  }
  void addCard(QGridLayout *g, int pos, int i, bool lib) {
    auto &e = library.entries[i];
    auto c = new Card(i, field(e, "game"));
    connect(c->action, &QPushButton::clicked, this, [this, i] {
      if (configured(library.entries[i]))
        launch(i);
      else
        download(i);
    });
    connect(c->remove, &QPushButton::clicked, this, [this, i] { uninstall(i); });
    c->remove->setVisible(lib);
    state(c);
    loadCover(field(e, "cover"), c->cover);
    g->addWidget(c, pos / 4, pos % 4);
  }
  void renderLibrary() {
    clearLayout(libGrid);
    clearLayout(libraryPager);
    QList<int> ready;
    for (int i = 0; i < library.entries.size(); ++i)
      if (configured(library.entries[i]))
        ready.append(i);
    empty->setVisible(ready.isEmpty());
    int total = qMax(1, int((ready.size() + 11) / 12));
    libraryPage = qBound(0, libraryPage, total - 1);
    int offset = libraryPage * 12;
    for (int j = 0; j < 12 && j + offset < ready.size(); ++j)
      addCard(libGrid, j, ready[j + offset], true);
    if (total > 1)
      pagination(libraryPager, libraryPage, total, [this](int n) {
        libraryPage = n;
        renderLibrary();
      });
  }
  void renderAll() {
    items = library.search(search->text());
    renderPage();
  }
  void renderPage() {
    clearLayout(allGrid);
    clearLayout(pager);
    int total = qMax(1, int((items.size() + 11) / 12));
    page = qBound(0, page, total - 1);
    for (int j = 0; j < 12; ++j) {
      int k = page * 12 + j;
      if (k < items.size())
        addCard(allGrid, j, items[k], false);
      else
        allGrid->addWidget(new QWidget, j / 4, j % 4);
    }
    pagination(pager, page, total, [this](int n) {
      page = n;
      renderPage();
    });
  }
  void pagination(QHBoxLayout *pager, int page, int total, std::function<void(int)> go) {
    auto pg = [&](QString s, int n, bool enabled, bool current = false) {
      auto b = button(s, current ? "pagecur" : "page", true);
      b->setFixedHeight(30);
      b->setEnabled(enabled);
      connect(b, &QPushButton::clicked, this, [go, n] { go(n); });
      pager->addWidget(b);
    };
    QList<int> nums;
    if (total <= 5) {
      for (int i = 1; i <= total; ++i)
        nums << i;
    } else {
      int lo = qMax(2, page), hi = qMin(total - 1, lo + 2);
      lo = qMax(2, hi - 2);
      nums << 1;
      for (int i = lo; i <= hi; ++i)
        nums << i;
      nums << total;
    }
    pager->addStretch(1);
    pg("上一页", page - 1, page > 0);
    int prev = 0;
    for (auto n : nums) {
      if (prev && n - prev > 1) {
        auto e = label("…", "pageellipsis");
        e->setFixedWidth(20);
        e->setAlignment(Qt::AlignCenter);
        pager->addWidget(e);
      }
      pg(QString::number(n), n - 1, true, page == n - 1);
      prev = n;
    }
    pg("下一页", page + 1, page + 1 < total);
    pager->addStretch(1);
  }
  void updateCards() {
    for (auto g : {allGrid, libGrid})
      for (int i = 0; i < g->count(); ++i)
        if (auto c = dynamic_cast<Card *>(g->itemAt(i)->widget()))
          state(c);
  }
  void placeNotice() {
    notice->move(qMax(12, (width() - notice->width()) / 2),
                 qMax(64, height() - notice->height() - 24));
  }
  void toast(QString s) {
    notice->setText(s);
    notice->setMaximumWidth(qMin(620, width() - 60));
    notice->adjustSize();
    placeNotice();
    notice->show();
    notice->raise();
    noticeTimer.start(3200);
  }
  void snapshot() {
    QSet<QString> paths;
    for (auto &e : library.entries)
      if (!field(e, "path").isEmpty())
        paths.insert(cleanPath(field(e, "path")));
    running = runningPaths(paths);
  }
  void tick() {
    snapshot();
    int n = 0;
    for (auto &e : library.entries)
      if (running.contains(cleanPath(field(e, "path"))))
        ++n;
    status->setText(n ? QString("运行中：%1").arg(n) : QString());
    if (autoHidden && !n)
      restore();
    updateCards();
  }
  void restore() {
    autoHidden = false;
    if (isMinimized())
      setWindowState(windowState() & ~Qt::WindowMinimized);
    show();
    raise();
    activateWindow();
  }
  void cleanup() {
    if (offline)
      return;
    snapshot();
    for (auto &s : running)
      stopExact(s);
  }
  void uninstall(int i) {
    auto &e = library.entries[i];
    if (!message(this, "卸载修改器", QString("是否卸载《%1》？").arg(field(e, "game")), true))
      return;
    try {
      auto file = field(e, "path"), cache = at(library.dir, "trainers_cache"),
           rel = QDir(cache).relativeFilePath(QFileInfo(file).absoluteFilePath());
      stopExact(file);
      if (safeRelative(rel) && rel.contains('/')) {
        auto name = rel.section('/', 0, 0);
        checkTreePath(cache, name);
        if (!QDir(at(cache, name)).removeRecursively())
          throw QString("部分文件仍在使用");
      } else if (QFile::exists(file) && !QFile::remove(file))
        throw QString("无法删除文件");
      pruneEmpty(cache);
      e["path"] = "";
      library.save();
      page = 0;
      renderLibrary();
      renderAll();
      toast("已卸载");
    } catch (const QString &err) {
      message(this, "卸载失败", err);
    }
  }
  struct Result {
    Entry entry;
    QString error;
  };
  void download(int i) {
    if (downloads.contains(i))
      return;
    if (!config()["download_ack"].toBool()) {
      if (!message(this, "下载声明",
                   "即将从作者官方网站（flingtrainer.com）下载该游戏的修改器。\n\n· "
                   "修改器著作权归原作者「风灵月影 (FLiNG)」及相应权利人所有\n· "
                   "本软件不打包、不再分发，只代为下载到你本机\n· "
                   "仅供单机游戏个人娱乐，禁止任何商业用途\n\n是否继续下载？",
                   true) ||
          !ack("download_ack"))
        return;
    }
    auto entry = library.entries[i];
    toast(QString("正在下载《%1》…").arg(field(entry, "game")));
    downloads.insert(i, Transfer{});
    updateCards();
    auto watch = new QFutureWatcher<Result>(this);
    connect(watch, &QFutureWatcher<Result>::finished, this, [this, watch, i] {
      auto r = watch->result();
      watch->deleteLater();
      downloads.remove(i);
      if (r.error.isEmpty()) {
        library.entries[i] = r.entry;
        try {
          library.save();
        } catch (const QString &s) {
          r.error = s;
        }
      }
      renderLibrary();
      renderAll();
      if (!r.error.isEmpty()) {
        toast(r.error);
        message(this, "下载失败", r.error);
      } else
        toast(QString("《%1》已下载完成，点击「启动」运行").arg(field(r.entry, "game")));
    });
    auto cache = at(library.dir, "trainers_cache");
    watch->setFuture(QtConcurrent::run([this, entry, i, cache] {
      try {
        auto post = [this, i](Transfer t) {
          QMetaObject::invokeMethod(this, [this, i, t] {
            if (downloads.contains(i)) {
              downloads[i] = t;
              updateCards();
            }
          }, Qt::QueuedConnection);
        };
        return Result{downloadEntry(entry, cache,
                         [&](qint64 done, qint64 total) { post({done, total, Transfer::Receiving}); },
                         [&] { post({0, -1, Transfer::Saving}); }), {}};
      } catch (const QString &s) {
        return Result{{}, s};
      }
    }));
  }
  void launch(int i) {
    if (launching.contains(i)) {
      toast("正在启动…");
      return;
    }
    auto entry = library.entries[i];
    if (!runningPaths({cleanPath(field(entry, "path"))}).isEmpty()) {
      toast("已经在运行了");
      return;
    }
    launching.insert(i);
    toast(QString("正在启动《%1》…").arg(field(entry, "game")));
    auto watch = new QFutureWatcher<Result>(this);
    connect(watch, &QFutureWatcher<Result>::finished, this, [this, i, watch] {
      auto result = watch->result();
      watch->deleteLater();
      launching.remove(i);
      if (library.entries[i] != result.entry) {
        library.entries[i] = result.entry;
        try {
          library.save();
        } catch (const QString &s) {
          message(this, "无法保存配置", s);
        }
      }
      if (!result.error.isEmpty()) {
        toast(result.error);
        message(this, "无法启动", result.error);
        return;
      }
      toast("已启动：" + QFileInfo(field(result.entry, "path")).fileName());
      QTimer::singleShot(800, this, [this] {
        tick();
        if (!running.isEmpty()) {
          autoHidden = true;
          hide();
        }
      });
    });
    watch->setFuture(QtConcurrent::run([entry]() mutable {
      try {
        auto path = prepareExecutable(entry);
        QProcess p;
        p.setProgram(QFileInfo(path).absoluteFilePath());
        p.setWorkingDirectory(QFileInfo(path).absolutePath());
        p.setStandardInputFile(QProcess::nullDevice());
        p.setStandardOutputFile(QProcess::nullDevice());
        p.setStandardErrorFile(QProcess::nullDevice());
        if (!p.startDetached())
          throw QString("启动失败：%1").arg(p.errorString());
        return Result{entry, {}};
      } catch (const QString &err) {
        return Result{entry, err};
      }
    }));
  }

protected:
  void closeEvent(QCloseEvent *e) override {
    cleanup();
    e->accept();
  }
  void resizeEvent(QResizeEvent *e) override {
    QMainWindow::resizeEvent(e);
    if (notice && notice->isVisible())
      placeNotice();
  }
  bool eventFilter(QObject *o, QEvent *e) override {
    if (o == bar) {
      if (e->type() == QEvent::MouseButtonRelease)
        drag.reset();
      if (e->type() == QEvent::MouseButtonPress || e->type() == QEvent::MouseMove) {
        auto m = static_cast<QMouseEvent *>(e);
        if (e->type() == QEvent::MouseButtonPress && m->button() == Qt::LeftButton &&
            !isMaximized())
          drag = m->globalPosition().toPoint() - frameGeometry().topLeft();
        else if (drag && m->buttons().testFlag(Qt::LeftButton))
          move(m->globalPosition().toPoint() - *drag);
      }
    }
    return QMainWindow::eventFilter(o, e);
  }
  bool nativeEvent(const QByteArray &type, void *data, qintptr *result) override {
    auto msg = static_cast<MSG *>(data);
    if (type == "windows_generic_MSG" && msg->message == WM_NCHITTEST && !isMaximized()) {
      RECT r{};
      GetWindowRect(msg->hwnd, &r);
      int x = GET_X_LPARAM(msg->lParam), y = GET_Y_LPARAM(msg->lParam),
          border = qRound(6 * devicePixelRatioF());
      bool l = abs(x - r.left) <= border, rr = abs(x - r.right + 1) <= border,
           t = abs(y - r.top) <= border, b = abs(y - r.bottom + 1) <= border;
      int hit = l    ? (t   ? HTTOPLEFT
                        : b ? HTBOTTOMLEFT
                            : HTLEFT)
                : rr ? (t   ? HTTOPRIGHT
                        : b ? HTBOTTOMRIGHT
                            : HTRIGHT)
                : t  ? HTTOP
                : b  ? HTBOTTOM
                     : 0;
      if (hit) {
        *result = hit;
        return true;
      }
    }
    return QMainWindow::nativeEvent(type, data, result);
  }
};
} // namespace
QWidget *createWindow(bool offline, QString dir) { return new Window(offline, dir); }
int runMain(QApplication &app) {
  HANDLE mutex = CreateMutexW(nullptr, FALSE, L"Local\\ModHub_Launcher_SingleInstance");
  if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
    HWND w = FindWindowW(nullptr, reinterpret_cast<LPCWSTR>(appName.utf16()));
    if (w) {
      ShowWindow(w, SW_RESTORE);
      SetForegroundWindow(w);
    }
    CloseHandle(mutex);
    return 0;
  }
  app.setStyleSheet(styleResource("main"));
  QScopedPointer<QWidget> w(createWindow());
  w->show();
  int status = app.exec();
  QThreadPool::globalInstance()->waitForDone();
  if (mutex)
    CloseHandle(mutex);
  return status;
}

