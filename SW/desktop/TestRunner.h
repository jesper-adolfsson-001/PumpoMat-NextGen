#pragma once
#include <QDialog>
#include <QHash>
#include <QJsonObject>
#include <QProcess>
#include <QSet>

class QTreeWidget;
class QTreeWidgetItem;
class QLabel;
class QTextBrowser;
class QPlainTextEdit;
class QProgressBar;

class TestRunner final : public QDialog {
 public:
  explicit TestRunner(QWidget* parent,QString root={});
  ~TestRunner() override;
  void reject() override;

 private:
  QProcess worker;
  void* job=nullptr;
  QString root,diagnostics,reportPath,reportError;
  QByteArray buffer;
  bool collecting=false,cancelled=false,received=false;
  QHash<QString,QTreeWidgetItem*> rows;
  QSet<QString> pending;
  int total=0,passed=0,failed=0,skipped=0;
  QTreeWidget* tree;
  QTreeWidgetItem* firstFailure=nullptr;
  QPushButton *run,*cancel,*refresh,*all,*none,*failures,*evidence,*report;
  QLabel *status,*title,*preview,*caption;
  QProgressBar* progress;
  QTextBrowser* description;
  QPlainTextEdit* details;

  void start(bool discover);
  void stop();
  void drain();
  void handle(const QJsonObject& message);
  void finish(int code);
  void controls();
  void inspect();
  void selectRows(bool checked,bool failedOnly=false);
};
