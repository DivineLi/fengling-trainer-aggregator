#include "modhub_version.h"
#include <windows.h>
#include "../src/widgets.h"
#include <iostream>
namespace {
void require(bool yes, const QString &msg) {
  if (!yes)
    throw msg;
}
void snap(QWidget *w, const QString &out, const QString &name) {
  qApp->processEvents();
  require(w->grab().save(at(out, "原生-" + name + ".png")), "保存截图失败");
}
QPushButton *buttonIn(QWidget *w, const QString &text) {
  for (auto b : w->findChildren<QPushButton *>())
    if (b->text() == text && b->isVisibleTo(w))
      return b;
  throw QString("缺少按钮 ") + text;
}
void advance(QWidget *w, QString caption) {
  buttonIn(w, caption)->click();
  qApp->processEvents();
}
QCheckBox *visibleOption(QWidget *window, const QString &caption) {
  for (auto option : window->findChildren<QCheckBox *>())
    if (option->text() == caption && option->isVisibleTo(window))
      return option;
  throw QString("找不到安装选项：") + caption;
}
void wizard(const QString &out, const QString &target, const QString &setup, bool shots,
            bool createDesktop, bool createStartMenu) {
  QString fail;
  QTimer::singleShot(30, [&] {
    auto w = qobject_cast<QDialog *>(qApp->activeModalWidget());
    try {
      require(w != nullptr, "打开安装窗口");
      auto capture = [&](int i) {
        if (shots)
          snap(w, out, "安装" + QString::number(i));
      };
      capture(0);
      advance(w, "下一步");
      capture(1);
      auto text = w->findChild<QTextBrowser *>();
      QCheckBox *agree = nullptr;
      for (auto c : w->findChildren<QCheckBox *>())
        if (c->isVisibleTo(w))
          agree = c;
      require(agree && !agree->isChecked(), "协议须由用户勾选");
      auto scroll = text->verticalScrollBar();
      auto next = buttonIn(w, "下一步");
      require(scroll->value() == 0 && scroll->maximum() > 8, "长协议初次打开时应从顶部显示");
      auto expectLocked = [&](const QString &position) {
        agree->click();
        require(!agree->isEnabled() && !agree->isChecked() && !next->isEnabled(),
                position + "不允许提前勾选协议或继续");
      };
      expectLocked("刚进入协议页时");
      scroll->setValue(scroll->maximum() / 2);
      expectLocked("滚动到中途时");
      scroll->setValue(scroll->maximum() - 1);
      expectLocked("距底部还有一个滚动单位时");
      scroll->setValue(scroll->maximum());
      require(agree->isEnabled() && !agree->isChecked() && !next->isEnabled(), "到底后须手动同意");
      agree->click();
      require(next->isEnabled(), "手动同意后开放下一步");
      agree->click();
      require(!next->isEnabled(), "取消同意后禁用下一步");
      agree->click();
      advance(w, "下一步");
      auto edit = w->findChild<QLineEdit *>();
      edit->setText(QDir::toNativeSeparators(QDir::root().filePath("示例目录")));
      capture(2);
      edit->setText(QDir::toNativeSeparators(target));
      advance(w, "下一步");
      auto desktop = visibleOption(w, "在桌面创建快捷方式");
      auto startMenu = visibleOption(w, "在开始菜单创建快捷方式");
      require(!desktop->isChecked() && !startMenu->isChecked(), "快捷方式默认均未勾选");
      capture(3);
      if (createDesktop)
        desktop->click();
      if (createStartMenu)
        startMenu->click();
      require(buttonIn(w, "安装")->isEnabled(), "快捷方式页直接安装");
      QTimer::singleShot(0, w, [&, w] {
        if (shots && w->findChild<QProgressBar *>()->isVisibleTo(w))
          snap(w, out, "安装4");
      });
      advance(w, "安装");
      require(buttonIn(w, "完成")->isEnabled(), "安装完成");
      capture(5);
      require(!visibleOption(w, "安装完成后立即启动")->isChecked(), "完成页默认不启动");
      advance(w, "完成");
    } catch (const QString &s) {
      fail = s;
      if (w)
        w->reject();
    }
  });
  setupUi(false, setup);
  require(fail.isEmpty(), fail);
}
void remove(const QString &out, QString target, bool clear) {
  QTimer tick;
  int stage = 0;
  QString fail;
  QObject::connect(&tick, &QTimer::timeout, [&] {
    auto w = qobject_cast<QDialog *>(qApp->activeModalWidget());
    if (!w)
      return;
    try {
      if (stage == 0) {
        auto c = w->findChild<QCheckBox *>();
        require(c && !c->isChecked(), "默认保留旧数据");
        if (!clear)
          snap(w, out, "卸载");
        c->setChecked(clear);
        ++stage;
        advance(w, "卸载");
      } else if (stage == 1) {
        ++stage;
        advance(w, "完成");
      }
    } catch (const QString &s) {
      fail = s;
      w->reject();
    }
  });
  tick.start(40);
  int code = setupUi(true, at(target, "uninstaller.exe"));
  require(code == 23 && stage == 2 && fail.isEmpty(), "卸载流程 " + fail);
}
} // namespace
int main(int argc, char **argv) {
  QApplication app(argc, argv);
  if (app.platformName() != "offscreen") return 3;
  QFont original = app.font();
  app.setFont(QFont("Microsoft YaHei UI", 10));
  if (argc != 3)
    return 2;
  QString error;
  QSettings installation("HKEY_CURRENT_USER\\Software\\ModHub-Migration-Verification-" +
                        QString::number(GetCurrentProcessId()),
                    QSettings::NativeFormat);
  try {
    auto args = app.arguments();
    auto out = args[1], setup = args[2];
    QTemporaryDir d;
    require(d.isValid(), "临时目录");
    qputenv("LOCALAPPDATA", d.path().toLocal8Bit());
    auto target = at(d.path(), "Install here");
    const auto desktopLink = at(d.path(), "Desktop/test.lnk");
    const auto menuLink = at(d.path(), "Programs/ModHub/test.lnk");
    wizard(out, target, setup, true, false, false);
    require(installation.value("DisplayVersion").toString() == MODHUB_VERSION_TEXT,
            "系统安装记录中的版本与当前版本一致");
    auto main = at(target, appName + ".exe");
    require(readFile(main) == readFile(at(rootDir(), appName + ".exe")) &&
                QFile::exists(at(target, "uninstaller.exe")),
            "已安装可执行文件一致");
    require(!QFile::exists(desktopLink) && !QFile::exists(menuLink), "默认安装不创建快捷方式");
    require(runningPaths({cleanPath(main)}).isEmpty(), "默认完成后不启动主程序");
    writeFile(at(target, "config.json"), "{\"disclaimer_ack\":true}");
    QDir().mkpath(at(target, "trainers_cache/test"));
    writeFile(at(target, "trainers_cache/test/data"), "previous");
    Library saved(target);
    saved.entries.front()["path"] = QDir::toNativeSeparators(at(target,"trainers_cache/test/data"));
    saved.save();
    writeFile(at(target, "keep.txt"), "unrelated");
    qApp->setStyleSheet("");
    qApp->setFont(original);
    remove(out, target, false);
    require(!QFile::exists(main) && readFile(at(target, "keep.txt")) == "unrelated" &&
                !QFile::exists(at(d.path(), "Desktop/test.lnk")),
            "卸载只处理清单文件");
    qApp->setFont(QFont("Microsoft YaHei UI", 10));
    target=at(d.path(),"Second installation");
    wizard(out, target, setup, false, true, false);
    auto installedMain = at(target, appName + ".exe");
    require(cleanPath(QFileInfo(desktopLink).symLinkTarget()) == cleanPath(installedMain) &&
                !QFile::exists(menuLink), "只勾选桌面时只创建桌面快捷方式");
    require(configured(Library(target).entries.front()),"换目录重装后原有条目可以启动");
    require(readFile(at(target, "trainers_cache/test/data")) == "previous" &&
                readFile(at(target, "config.json")).contains("disclaimer_ack"),
            "重装还原数据");
    remove(out, target, true);
    require(!QFile::exists(at(target, "trainers_cache")) &&
                !QFile::exists(at(d.path(), appName + "_数据备份/config.json")),
            "选择清除后移除数据");
    require(!QFile::exists(desktopLink), "卸载移除桌面快捷方式");
    wizard(out, target, setup, false, false, true);
    require(!QFile::exists(desktopLink) &&
                cleanPath(QFileInfo(menuLink).symLinkTarget()) == cleanPath(installedMain),
            "只勾选开始菜单时只创建开始菜单快捷方式");
    remove(out, target, true);
    std::cout << "PASS install, opt-in shortcuts, default no launch, preserve, uninstall, reinstall, clear\n";
  } catch (const QString &s) {
    error = s;
  }
  installation.remove("");
  if (!error.isEmpty()) {
    std::cerr << error.toUtf8().constData() << '\n';
    return 1;
  }
  return 0;
}

