#pragma once
#include "common.h"
inline QLabel *label(const QString &text, const QString &name = {}) {
  auto w = new QLabel(text);
  if (!name.isEmpty())
    w->setObjectName(name);
  return w;
}
inline QLabel *styled(const QString &s, const QString &css, bool wrap = false) {
  auto w = label(s);
  w->setStyleSheet(css);
  w->setWordWrap(wrap);
  return w;
}
inline QPushButton *button(const QString &text, const QString &name = {}, bool hand = false) {
  auto w = new QPushButton(text);
  if (!name.isEmpty())
    w->setObjectName(name);
  if (hand)
    w->setCursor(Qt::PointingHandCursor);
  return w;
}
inline QVBoxLayout *column(QWidget *w, int l, int t, int r, int b, int s) {
  auto v = new QVBoxLayout(w);
  v->setContentsMargins(l, t, r, b);
  v->setSpacing(s);
  return v;
}
inline QString styleResource(const char *name) {
  return QString::fromUtf8(readFile(":/" + QString(name) + ".qss"));
}
QWidget *createWindow(bool offline = false, QString directory = rootDir());
