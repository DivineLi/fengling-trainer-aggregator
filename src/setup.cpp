#include <windows.h>
#include "widgets.h"
#include "modhub_version.h"
#include <shlobj.h>
#include <shobjidl.h>
namespace {
#ifdef MODHUB_SETUP_TEST
const QString uninstallKey = "HKEY_CURRENT_USER\\Software\\ModHub-Migration-Verification-" +
                             QString::number(GetCurrentProcessId());
#else
const QString uninstallKey =
    "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\FengLingTrainerAggregator";
#endif
QString localDir() { return qEnvironmentVariable("LOCALAPPDATA"); }
QString backupDir() { return at(localDir(), appName + "_数据备份"); }
const QStringList dataNames{"config.json", "trainers.json", "trainers_cache"};
QString exeName() { return appName + ".exe"; }
QString defaultDir() { return at(localDir(), "Programs/" + appName); }
QStringList payload() {
  auto bytes = readFile(at(rootDir(), "payload.lst"));
  QStringList files = QString::fromUtf8(bytes).split('\n', Qt::SkipEmptyParts);
  for (auto &s : files) {
    s = s.trimmed();
    if (!safeRelative(s))
      throw QString("安装文件清单无效");
  }
  if (!files.contains(exeName()) || !files.contains("platforms/qwindows.dll"))
    throw QString("缺少完整的安装文件");
  return files;
}
void copyFile(QString from, QString to) {
  QFile f(from);
  if (!f.open(QIODevice::ReadOnly) || !QDir().mkpath(QFileInfo(to).absolutePath()))
    throw QString("无法复制：%1").arg(from);
  QSaveFile dest(to);
  if (!dest.open(QIODevice::WriteOnly))
    throw QString("无法写入：%1").arg(to);
  while (!f.atEnd()) {
    auto part = f.read(1024 * 1024);
    if (part.isEmpty() || dest.write(part) != part.size())
      throw QString("复制失败：%1").arg(from);
  }
  if (!dest.commit())
    throw QString("保存失败：%1").arg(to);
}
void copyData(QString source, QString dest, bool overwrite) {
  if (cleanPath(source) == cleanPath(dest))
    return;
  for (auto n : dataNames) {
    checkTreePath(source, n);
    auto p = at(source, n);
    if (!QFileInfo::exists(p))
      continue;
    auto copy = [&](QString rel) {
      checkTreePath(source, rel);
      checkTreePath(dest, rel);
      if (overwrite || !QFile::exists(at(dest, rel)))
        copyFile(at(source, rel), at(dest, rel));
    };
    if (QFileInfo(p).isDir()) {
      QDirIterator it(p, QDir::Files | QDir::Hidden | QDir::NoSymLinks,
                      QDirIterator::Subdirectories);
      while (it.hasNext())
        copy(QDir(source).relativeFilePath(it.next()));
    } else
      copy(n);
  }
}
QString known(REFKNOWNFOLDERID id) {
  PWSTR result = nullptr;
  if (FAILED(SHGetKnownFolderPath(id, 0, nullptr, &result)))
    throw QString("无法获取快捷方式目录");
  auto path = QString::fromWCharArray(result);
  CoTaskMemFree(result);
  return path;
}
QStringList shortcuts() {
#ifdef MODHUB_SETUP_TEST
  return {at(localDir(), "Desktop/test.lnk"), at(localDir(), "Programs/ModHub/test.lnk")};
#else
  return {at(known(FOLDERID_Desktop), appName + ".lnk"),
          at(known(FOLDERID_Programs), appName + "/" + appName + ".lnk")};
#endif
}
void makeLink(QString link, QString dir) {
  QDir().mkpath(QFileInfo(link).absolutePath());
  IShellLinkW *s = nullptr;
  HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&s));
  if (SUCCEEDED(hr)) {
    s->SetPath(at(dir, exeName()).toStdWString().c_str());
    s->SetWorkingDirectory(dir.toStdWString().c_str());
    s->SetDescription(appName.toStdWString().c_str());
    s->SetIconLocation(at(dir, "logo.ico").toStdWString().c_str(), 0);
    IPersistFile *p = nullptr;
    hr = s->QueryInterface(IID_PPV_ARGS(&p));
    if (SUCCEEDED(hr)) {
      hr = p->Save(QDir::toNativeSeparators(link).toStdWString().c_str(), TRUE);
      p->Release();
    }
    s->Release();
  }
  if (FAILED(hr))
    throw QString("创建快捷方式失败：%1").arg(link);
}
void validateTarget(const QString &s) {
  if (!QDir::isAbsolutePath(s) || QDir(s).isRoot() || cleanPath(s) == cleanPath(rootDir()) ||
      cleanPath(s) == cleanPath(backupDir()) ||
      cleanPath(backupDir()).startsWith(cleanPath(s) + "/") ||
      cleanPath(s).startsWith(cleanPath(backupDir()) + "/"))
    throw QString("请选择独立的程序安装目录");
  checkTreePath(s, exeName());
}
void registerInstall(const QString &dir, qint64 bytes) {
  QSettings reg(uninstallKey, QSettings::NativeFormat);
  reg.setValue("DisplayName", appName);
  reg.setValue("DisplayVersion", MODHUB_VERSION_TEXT);
  reg.setValue("Publisher", appName + " 项目");
  reg.setValue("InstallLocation", QDir::toNativeSeparators(dir));
  reg.setValue("UninstallString",
               "\"" + QDir::toNativeSeparators(at(dir, "uninstaller.exe")) + "\"");
  reg.setValue("DisplayIcon", "\"" + QDir::toNativeSeparators(at(dir, exeName())) + "\"");
  reg.setValue("NoModify", 1);
  reg.setValue("NoRepair", 1);
  reg.setValue("EstimatedSize", int(bytes / 1024));
  reg.sync();
  if (reg.status() != QSettings::NoError)
    throw QString("写入卸载信息失败");
}
class InstallWizard : public QDialog {
  enum Page { Welcome, License, Destination, Shortcuts, Installing, Complete };

  QStackedWidget *stack = new QStackedWidget;
  QCheckBox *agree, *desktop, *start, *launch;
  QTextBrowser *license;
  QLineEdit *directory;
  QLabel *status;
  QProgressBar *progress;
  QPushButton *back, *next, *cancel;
  QString bundle, target;
  bool busy = false;
  bool reachedLicenseEnd = false;

public:
  explicit InstallWizard(const QString &bundlePath) : bundle(bundlePath) {
    setWindowTitle("安装 " + appName);
    setWindowFlag(Qt::FramelessWindowHint);
    resize(640, 520);
    setStyleSheet(styleResource("install"));
    auto root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->addWidget(stack, 1);
    auto addPage = [&](Page id, int top, int bottom, int gap) {
      auto p = new QWidget;
      stack->insertWidget(id, p);
      return column(p, 40, top, 40, bottom, gap);
    };
    auto v = addPage(Welcome, 48, 20, 18);
    auto icon = label("");
    icon->setPixmap(
        windowIcon().pixmap(QSize(72, 72), devicePixelRatioF()));
    v->addWidget(icon, 0, Qt::AlignCenter);
    v->addWidget(label("欢迎安装 " + appName, "title"));
    auto sub = label("本软件是修改器管理与启动框架，不包含任何修改器程序本体。\n安装程"
                     "序将在本机复制程序文件、创建快捷方式并写入卸载信息。",
                     "sub");
    sub->setWordWrap(true);
    v->addWidget(sub);
    v->addStretch(1);
    v = addPage(License, 30, 16, 12);
    v->addWidget(label("版权与使用声明", "title"));
    license = new QTextBrowser;
    license->setOpenExternalLinks(true);
    license->setMarkdown(QString::fromUtf8(readFile(":/DISCLAIMER.md")));
    v->addWidget(license, 1);
    agree = new QCheckBox("我已阅读并同意上述声明与开源协议");
    agree->setEnabled(false);
    v->addWidget(agree);
    auto scroll = license->verticalScrollBar();
    connect(scroll, &QScrollBar::valueChanged, this, [this] { checkScroll(); });
    connect(scroll, &QScrollBar::rangeChanged, this, [this] { checkScroll(); }, Qt::QueuedConnection);
    connect(agree, &QCheckBox::toggled, this, [this] { updateNavigation(); });
    v = addPage(Destination, 30, 16, 12);
    v->addWidget(label("选择安装位置", "title"));
    auto row = new QHBoxLayout;
    auto previous =
        QSettings(uninstallKey, QSettings::NativeFormat).value("InstallLocation").toString();
    directory =
        new QLineEdit(QDir::toNativeSeparators(previous.isEmpty() ? defaultDir() : previous));
    row->addWidget(directory, 1);
    auto browse = button("浏览");
    row->addWidget(browse);
    connect(browse, &QPushButton::clicked, this, [this] {
      auto dir = QFileDialog::getExistingDirectory(this, "选择安装目录", directory->text());
      if (!dir.isEmpty())
        directory->setText(QDir::toNativeSeparators(dir));
    });
    v->addLayout(row);
    auto hint = label("程序仅安装在所选目录内，个人数据与下载文件保存在程序目录下。", "hint");
    hint->setWordWrap(true);
    v->addWidget(hint);
    v->addStretch(1);
    v = addPage(Shortcuts, 30, 16, 12);
    v->addWidget(label("创建快捷方式", "title"));
    desktop = new QCheckBox("在桌面创建快捷方式");
    start = new QCheckBox("在开始菜单创建快捷方式");
    for (auto c : {desktop, start})
      v->addWidget(c);
    v->addStretch(1);
    v = addPage(Installing, 40, 16, 16);
    v->addWidget(label("正在安装", "title"));
    status = label("准备安装…", "sub");
    v->addWidget(status);
    progress = new QProgressBar;
    progress->setRange(0, 100);
    v->addWidget(progress);
    v->addStretch(1);
    v = addPage(Complete, 48, 16, 16);
    v->addWidget(label("安装完成", "title"));
    auto done = label(appName + " 已安装到所选目录。", "sub");
    done->setWordWrap(true);
    v->addWidget(done);
    launch = new QCheckBox("安装完成后立即启动");
    v->addWidget(launch);
    v->addStretch(1);
    auto nav = new QHBoxLayout;
    nav->setContentsMargins(24, 8, 24, 18);
    nav->addStretch(1);
    back = button("上一步");
    next = button("下一步", "primary");
    cancel = button("取消");
    for (auto b : {back, next, cancel})
      nav->addWidget(b);
    root->addLayout(nav);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(back, &QPushButton::clicked, this, [this] {
      stack->setCurrentIndex(stack->currentIndex() - 1);
      updateNavigation();
    });
    connect(next, &QPushButton::clicked, this, [this] { advance(); });
    connect(stack, &QStackedWidget::currentChanged, this, [this](int index) {
      if (index == License)
        checkScroll();
    });
    updateNavigation();
  }
  void reject() override {
    if (!busy)
      QDialog::reject();
  }

private:
  void checkScroll() {
    if (stack->currentIndex() != License || !license->isVisible() || license->document()->isEmpty())
      return;
    const auto scroll = license->verticalScrollBar();
    if (scroll->maximum() > 0 && scroll->value() == scroll->maximum())
      reachedLicenseEnd = true;
    // 布局完成前滚动范围也可能是零，勾选前还要检查正文高度。
    const auto height = license->document()->size().height();
    const bool fits = scroll->maximum() == 0 && height > 0 && height <= license->viewport()->height();
    agree->setEnabled(reachedLicenseEnd || fits);
  }
  void updateNavigation() {
    const int page = stack->currentIndex();
    back->setVisible(page > Welcome && page < Installing);
    cancel->setVisible(page < Installing);
    switch (page) {
    case Shortcuts:  next->setText("安装"); break;
    case Installing: next->setText("正在安装…"); break;
    case Complete:   next->setText("完成"); break;
    default:         next->setText("下一步"); break;
    }
    next->setEnabled(!busy && (page != License || (agree->isEnabled() && agree->isChecked())));
  }
  void advance() {
    const int page = stack->currentIndex();
    if (page == Complete) {
      if (launch->isChecked())
        QProcess::startDetached(at(target, exeName()), {}, target);
      accept();
      return;
    }
    if (page == Destination) {
      target = QDir::fromNativeSeparators(directory->text().trimmed());
      if (target.isEmpty())
        target = defaultDir();
      target = QDir::cleanPath(target);
      try {
        validateTarget(target);
      } catch (const QString &s) {
        QMessageBox::warning(this, "安装失败", s);
        return;
      }
    }
    if (page == Shortcuts) {
      stack->setCurrentIndex(Installing);
      progress->setValue(0);
      busy = true;
      updateNavigation();
      try {
        install();
      } catch (const QString &s) {
        busy = false;
        stack->setCurrentIndex(Shortcuts);
        updateNavigation();
        QMessageBox::warning(this, "安装失败", s);
        return;
      }
      busy = false;
      stack->setCurrentIndex(Complete);
    } else {
      stack->setCurrentIndex(page + 1);
    }
    updateNavigation();
  }
  void showProgress(const QString &s, int n) {
    status->setText(s);
    progress->setValue(n);
    QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
  }
  void install() {
    auto files = payload();
    validateTarget(target);
    if (cleanPath(bundle) == cleanPath(at(target, "uninstaller.exe")))
      throw QString("请从安装包启动安装");
    stopExact(at(target, exeName()));
    if (!QDir().mkpath(target))
      throw QString("无法创建安装目录");
    const bool restoreLibrary = !QFile::exists(at(target, "trainers.json")) &&
                                QFile::exists(at(backupDir(), "trainers.json"));
    copyData(backupDir(), target, false);
    if (restoreLibrary) {
      auto db = at(target, "trainers.json");
      auto data = QJsonDocument::fromJson(readFile(db)).object();
      auto entries = data["trainers"].toArray();
      bool changed = false;
      const auto previous = QString::fromUtf8(readFile(at(backupDir(), "原安装目录.txt")));
      for (int i = 0; i < entries.size(); ++i) {
        auto e = entries[i].toObject();
        auto old = QDir::fromNativeSeparators(field(e, "path"));
        if (old.isEmpty() || QFileInfo(old).isFile())
          continue;
        auto rel = previous.isEmpty() ? QString() : QDir(previous).relativeFilePath(old);
        if (previous.isEmpty()) {
          auto marker = old.lastIndexOf("/trainers_cache/", -1, Qt::CaseInsensitive);
          if (marker >= 0)
            rel = old.mid(marker + 1);
        }
        if (rel.startsWith("trainers_cache/", Qt::CaseInsensitive) && safeRelative(rel) &&
            QFileInfo(at(target, rel)).isFile()) {
          e["path"] = QDir::toNativeSeparators(at(target, rel));
          entries[i] = e;
          changed = true;
        }
      }
      if (changed) {
        data["trainers"] = entries;
        writeFile(db, QJsonDocument(data).toJson());
      }
    }
    // 核对旧图标的大小和摘要，避免误删用户的同名图片。
    const auto oldLogo = at(target, "logo.png");
    if (QFileInfo(oldLogo).size() == 1706950) {
      checkTreePath(target, "logo.png");
      if (QCryptographicHash::hash(readFile(oldLogo), QCryptographicHash::Sha256).toHex() ==
          "134acb1f33716997bb8f66f3c36d29f94e3d4615b1177746ccb3dc28b5fcc01b" && !QFile::remove(oldLogo))
        throw QString("无法移除旧图标：%1").arg(oldLogo);
    }
    qint64 size = 0;
    int n = 0;
    for (auto name : files) {
      checkTreePath(target, name);
      auto path = at(target, name);
      if (name != "trainers.json" || !QFile::exists(path))
        copyFile(at(rootDir(), name), path);
      size += QFileInfo(path).size();
      showProgress("正在复制：" + name, ++n * 70 / files.size());
    }
    checkTreePath(target, "uninstaller.exe");
    copyFile(bundle, at(target, "uninstaller.exe"));
    size += QFileInfo(bundle).size();
    showProgress("正在写入卸载信息…", 85);
    registerInstall(target, size);
    showProgress("正在创建快捷方式…", 92);
    auto links = shortcuts();
    if (desktop->isChecked())
      makeLink(links[0], target);
    if (start->isChecked())
      makeLink(links[1], target);
    showProgress("完成", 100);
  }
};
int uninstallDialog(QString self) {
  QDialog d;
  d.setWindowTitle("卸载 " + appName);
  d.setWindowFlag(Qt::FramelessWindowHint);
  d.setFixedSize(480, 300);
  d.setStyleSheet(styleResource("install"));
  auto v = column(&d, 26, 24, 26, 20, 14);
  v->addWidget(label("卸载 " + appName, "title"));
  auto tip = label("确定要从这台电脑卸载本软件吗？卸载前会先关闭正在运行的程序。");
  tip->setWordWrap(true);
  v->addWidget(tip);
  auto clear = new QCheckBox("同时清空我的数据（配置、下载记录、已下载的修改器）");
  v->addWidget(clear);
  auto note = label("不勾选时会把数据保留到本机备份目录，下次安装可继续使用。", "note");
  note->setWordWrap(true);
  v->addWidget(note);
  v->addStretch(1);
  auto row = new QHBoxLayout;
  row->addStretch(1);
  auto cancel = button("取消"), ok = button("卸载", "primary");
  row->addWidget(cancel);
  row->addWidget(ok);
  v->addLayout(row);
  QObject::connect(cancel, &QPushButton::clicked, &d, &QDialog::reject);
  QObject::connect(ok, &QPushButton::clicked, &d, &QDialog::accept);
  if (!d.exec())
    return 0;
  auto dir = QFileInfo(self).absolutePath();
  try {
    validateTarget(dir);
    QSettings reg(uninstallKey, QSettings::NativeFormat);
    if (cleanPath(reg.value("InstallLocation").toString()) != cleanPath(dir) ||
        QFileInfo(self).fileName().compare("uninstaller.exe", Qt::CaseInsensitive))
      throw QString("此文件不在已登记的安装目录内");
    auto files = payload();
    stopExact(at(dir, exeName()));
    if (!clear->isChecked()) {
      copyData(dir, backupDir(), true);
      writeFile(at(backupDir(), "原安装目录.txt"), dir.toUtf8());
    } else if (QFileInfo(backupDir()).isDir()) {
      for (const auto &name : dataNames + QStringList{"原安装目录.txt"}) {
        checkTreePath(backupDir(), name);
        auto path = at(backupDir(), name);
        if (!QFileInfo::exists(path))
          continue;
        if (!(QFileInfo(path).isDir() ? QDir(path).removeRecursively() : QFile::remove(path)))
          throw QString("无法清空备份：") + path;
      }
      QDir().rmdir(backupDir());
    }
    QSet<QString> dirs;
    for (auto name : files + dataNames) {
      checkTreePath(dir, name);
      auto p = at(dir, name);
      if (QFileInfo(p).isDir()) {
        if (name != "trainers_cache" || !QDir(p).removeRecursively())
          throw QString("无法删除：%1").arg(p);
      } else if (QFile::exists(p) && !QFile::remove(p))
        throw QString("无法删除：%1").arg(p);
      auto sub = QFileInfo(name).path();
      while (sub != ".") {
        dirs.insert(sub);
        sub = QFileInfo(sub).path();
      }
    }
    QStringList folders = dirs.values();
    std::sort(folders.begin(), folders.end(), [](auto &a, auto &b) { return a.size() > b.size(); });
    for (auto &rel : folders)
      QDir().rmdir(at(dir, rel));
    auto links = shortcuts();
    for (auto &p : links)
      QFile::remove(p);
    QDir().rmdir(QFileInfo(links[1]).absolutePath());
    reg.remove("");
    reg.sync();
  } catch (const QString &s) {
    QMessageBox::warning(&d, "卸载失败", s);
    return 1;
  }
  QDialog done;
  done.setWindowFlag(Qt::FramelessWindowHint);
  done.setWindowTitle("卸载完成");
  done.setFixedSize(420, 200);
  done.setStyleSheet(styleResource("install"));
  v = column(&done, 26, 24, 26, 20, 14);
  v->addWidget(label("卸载完成", "title"));
  QString text = "软件已卸载完成，残留文件将在退出后自动清理。";
  if (!clear->isChecked())
    text += "\n您的个人数据已保留在本机备份目录。";
  auto l = label(text);
  l->setWordWrap(true);
  v->addWidget(l);
  v->addStretch(1);
  row = new QHBoxLayout;
  row->addStretch(1);
  ok = button("完成", "primary");
  row->addWidget(ok);
  v->addLayout(row);
  QObject::connect(ok, &QPushButton::clicked, &done, &QDialog::accept);
  done.exec();
  return 23;
}
} // namespace
int setupUi(bool uninstall, const QString &bundle) {
  auto hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  qApp->styleHints()->setColorScheme(Qt::ColorScheme::Light);
  qApp->setWindowIcon(QIcon(":/logo.ico"));
  qApp->setStyleSheet(styleResource("install"));
  int ret = 0;
  if (uninstall)
    ret = uninstallDialog(bundle);
  else {
    InstallWizard wizard(bundle);
    wizard.exec();
  }
  if (SUCCEEDED(hr))
    CoUninitialize();
  return ret;
}
