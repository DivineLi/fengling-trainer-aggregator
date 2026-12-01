#include "widgets.h"
int main(int argc, char **argv) {
  QApplication app(argc, argv);
  const auto args = app.arguments();
  if (!args.contains("--uninstall"))
    app.setFont(QFont("Microsoft YaHei UI", 10));
  if (args.size() == 3 && (args[1] == "--install" || args[1] == "--uninstall"))
    return setupUi(args[1] == "--uninstall", args[2]);
  return runMain(app);
}
