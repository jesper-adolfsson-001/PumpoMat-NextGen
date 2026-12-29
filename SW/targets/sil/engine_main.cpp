#include "Session.h"
#include <QJsonDocument>
#include <iostream>
#include <QCoreApplication>

namespace {
QJsonObject error(const char* code,const char* message,qint64 time) {
  return {{"ok",false},{"version",sil::Session::version},{"timeUs",time},
          {"error",QJsonObject{{"code",code},{"message",message}}}};
}
}

int main(int argc,char** argv) {
  QCoreApplication app(argc,argv);
  sil::Session session;
  qint64 time=0;
  std::cin.tie(nullptr);
  constexpr int limit=65536;
  while (!session.finished()) {
    QByteArray line;
    int ch;
    // Drain an oversized line before replying so the next request stays framed.
    while ((ch=std::cin.get())!=EOF && ch!='\n')
      if (line.size()<=limit) line.append(char(ch));
    if (line.isEmpty() && ch==EOF) break;
    QCoreApplication::processEvents();
    QJsonObject reply;
    if (line.size()>limit) reply=error("too_large","Request exceeds 65536 bytes",time);
    else {
      QJsonParseError parse;
      const auto doc=QJsonDocument::fromJson(line,&parse);
      if (parse.error!=QJsonParseError::NoError || !doc.isObject())
        reply=error("invalid_json","Expected one JSON object per line",time);
      else reply=session.execute(doc.object());
    }
    time=reply.value("timeUs").toInteger();
    std::cout << QJsonDocument(reply).toJson(QJsonDocument::Compact).constData() << std::endl;
    if (!std::cout) return 1;
  }
  return std::cin.bad() ? 1 : 0;
}
