#include "common.h"
#include <algorithm>

static QString normalizedName(QString s, bool chinese = true) {
  static const QRegularExpression both("[^a-z0-9一-鿿]"), eng("[^a-z0-9]");
  return s.toLower().remove(chinese ? both : eng);
}
static QString decodeHtmlEntities(QString s) {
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
static Entry withEntryDefaults(Entry e) {
  static const Entry defaults{{"en_name", ""},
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
static void mergeSavedSettings(Entry &entry, const Entry &saved) {
  for (auto k : {"version", "path"})
    if (!field(saved, k).isEmpty())
      entry[k] = saved[k];
  if (field(entry, "note").isEmpty())
    entry["note"] = saved["note"];
  auto processes = entry["processes"].toArray();
  for (auto p : saved["processes"].toArray())
    if (!processes.contains(p))
      processes.append(p);
  entry["processes"] = processes;
  if (saved["win_w"].toInt() && saved["win_h"].toInt()) {
    entry["win_w"] = saved["win_w"];
    entry["win_h"] = saved["win_h"];
  }
}

Library::Library(QString base) : dir(base) {
  aliases = QJsonDocument::fromJson(readFile(":/aliases.json")).object();
  QHash<QString, int> ids, english;
  for (auto v : QJsonDocument::fromJson(readFile(":/games.json")).array()) {
    auto e = withEntryDefaults(v.toObject());
    for (auto key : {"game", "en_name"})
      e[key] = decodeHtmlEntities(field(e, key));
    int i = ids.value(field(e, "id"), entries.size());
    ids[field(e, "id")] = i;
    if (i == entries.size())
      entries.append(e);
    else
      entries[i] = e;
    english[normalizedName(field(e, "en_name"), false)] = i;
  }
  auto data = QJsonDocument::fromJson(readFile(at(dir, "trainers.json"))).object();
  version = data.value("version").toString("1.0");
  for (auto v : data["trainers"].toArray()) {
    auto e = withEntryDefaults(v.toObject());
    int i = ids.value(field(e, "id"), english.value(normalizedName(field(e, "en_name"), false), -1));
    if (i < 0) {
      if (!field(e, "path").isEmpty()) {
        ids[field(e, "id")] = entries.size();
        entries.append(e);
      }
      continue;
    }
    mergeSavedSettings(entries[i], e);
  }
  // 排序期间始终使用同一份安装状态，避免文件变动影响比较结果。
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
  const auto kw = text.trimmed().toLower(), key = normalizedName(kw);
  QSet<QString> translated;
  if (!key.isEmpty())
    for (auto it = aliases.begin(); it != aliases.end(); ++it) {
      auto alias = normalizedName(it.key());
      if (!alias.isEmpty() && (alias.contains(key) || key.contains(alias)))
        translated.insert(normalizedName(it.value().toString()));
    }
  QList<int> hits;
  for (int i = 0; i < entries.size(); ++i) {
    auto &e = entries[i];
    auto en = field(e, "en_name").toLower();
    if (kw.isEmpty() || field(e, "game").contains(kw, Qt::CaseInsensitive) || en.contains(kw) ||
        (!key.isEmpty() && (normalizedName(en).contains(key) || translated.contains(normalizedName(en)))))
      hits.append(i);
  }
  return hits;
}
