#include "Window.h"
#include "TestRunner.h"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QFontDatabase>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTest>
#include <QTreeWidget>
#include <QTextBrowser>
#include <cstdio>
#include <cstdlib>
#include <windows.h>

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr,"Line %d: %s\n",__LINE__,#expr); std::exit(1); } } while (false)

namespace {
QPushButton* button(QWidget& w,const QString& id) {
  auto result=w.findChild<QPushButton*>(id);
  CHECK(result);
  return result;
}

void waitForRunner(QWidget& runner) {
  auto refresh=button(runner,"refreshTests");
  CHECK(QTest::qWaitFor([&]{ return refresh->isEnabled(); },20000));
  auto status=runner.findChild<QLabel*>("testStatus")->text();
  auto detail=runner.findChild<QPlainTextEdit*>("testDetails")->toPlainText();
  std::fprintf(stderr,"%s\n%s\n",qPrintable(status),qPrintable(detail.left(1200)));
}

QByteArray reportHtml(QWidget& runner) {
  auto open=button(runner,"openReport");
  CHECK(open->isEnabled());
  QFile html(open->toolTip());
  CHECK(html.open(QIODevice::ReadOnly));
  return html.readAll();
}

QTreeWidgetItem* scenario(QTreeWidget* tree,QString name) {
  auto matches=tree->findItems(name,Qt::MatchExactly|Qt::MatchRecursive);
  CHECK(matches.size()==1);
  return matches.first();
}
}

int main(int argc,char** argv) {
  QApplication app(argc,argv);
  for (auto file:{"segoeui.ttf","segoeuib.ttf","seguisb.ttf","consola.ttf"})
    QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR")+"/Fonts/"+file);
  QTemporaryDir temp(QDir::currentPath()+"/runner-XXXXXX");
  CHECK(temp.isValid());
  Window window(temp.path());
  window.show();
  if (window.runtime().playing()) button(window,"play")->click();
  const auto time=window.runtime().now();
  button(window,"openTestRunner")->click();
  auto runner=window.findChild<QDialog*>("testRunner");
  CHECK(runner && runner->isVisible());
  waitForRunner(*runner);
  auto tree=runner->findChild<QTreeWidget*>("testCases");
  auto one=scenario(tree,"test_collected_rain[90]");
  button(*runner,"selectNoTests")->click();
  auto run=button(*runner,"runTests");
  CHECK(!run->isEnabled());
  auto description=runner->findChild<QTextBrowser*>("testDescription");
  tree->setCurrentItem(one);
  CHECK(description && description->isVisible());
  CHECK(description->toPlainText().contains("90 L/min"));
  CHECK(description->toPlainText().contains("Expected result"));
  one->setCheckState(0,Qt::Checked);
  CHECK(run->isEnabled());
  run->click();
  CHECK(!run->isEnabled());
  waitForRunner(*runner);
  CHECK(one->text(1)=="Passed" && scenario(tree,"test_collected_rain[3]")->text(1).isEmpty());
  CHECK(runner->findChild<QProgressBar*>()->value()==1);
  auto single=reportHtml(*runner);
  CHECK(single.contains("90 L/min"));
  CHECK(single.contains("test_collected_rain[90]") && !single.contains("test_collected_rain[3]"));
  CHECK(window.runtime().now()==time);
  CHECK(!runner->findChild<QLabel*>("testScreen")->pixmap().isNull());
  auto watering=scenario(tree,"test_water_now");
  one->parent()->setCheckState(0,Qt::Checked);
  run->click();
  waitForRunner(*runner);
  CHECK(watering->text(1)=="Passed" && scenario(tree,"test_collected_rain[3]")->text(1)=="Passed");
  CHECK(reportHtml(*runner).contains("\"complete\":true"));
  tree->setCurrentItem(watering);
  CHECK(runner->findChild<QPlainTextEdit*>("testDetails")->toPlainText().contains("Delivered"));
  runner->resize(1100,720);
  QApplication::processEvents();
  CHECK(runner->grab().save("test-runner.png"));
  button(*runner,"selectNoTests")->click();
  auto stats=scenario(tree,"test_stats_ytd_recovery");
  CHECK(stats->parent()->text(0)=="test_stats.py");
  tree->setCurrentItem(stats);
  CHECK(description->toPlainText().contains("all scheduled demand"));
  stats->parent()->setCheckState(0,Qt::Checked);
  run->click();
  waitForRunner(*runner);
  for (int i=0;i<stats->parent()->childCount();++i)
    CHECK(stats->parent()->child(i)->text(1)=="Passed");
  CHECK(window.runtime().now()==time && !runner->findChild<QLabel*>("testScreen")->pixmap().isNull());
  auto statsReport=reportHtml(*runner);
  CHECK(statsReport.contains("stats.year.saved_permille") && !statsReport.contains("test_water_now"));
  CHECK(runner->grab().save("test-runner-stats.png"));
  runner->close();

  // Exercise failures and cancellation in a disposable project, so normal
  // discovery never finds the intentionally failing and blocking probes.
  QDir root(temp.path());
  CHECK(root.mkpath("tests/python") && root.mkpath("pumpomat_sil"));
  QDir src(SIL_PROJECT_ROOT);
  CHECK(QFile::copy(src.filePath("pyproject.toml"),root.filePath("pyproject.toml")));
  CHECK(QFile::copy(src.filePath("tests/python/conftest.py"),root.filePath("tests/python/conftest.py")));
  src.cd("pumpomat_sil");
  for (auto file:src.entryList({"*.py","report.html"},QDir::Files))
    CHECK(QFile::copy(src.filePath(file),root.filePath("pumpomat_sil/"+file)));
  QFile script(root.filePath("tests/python/test_probe.py"));
  CHECK(script.open(QIODevice::WriteOnly));
  script.write(R"(
import time
from pathlib import Path
import pytest

def test_fail(sil):
    sil.boot()
    assert False, "intentional runner failure"

def test_skip():
    pytest.skip("not applicable")

def test_wait(sil):
    sil.boot()
    Path("started").write_text(str(sil._process.pid))
    time.sleep(60)
)");
  script.close();
  TestRunner probe(&window,temp.path());
  probe.show();
  waitForRunner(probe);
  auto cases=probe.findChild<QTreeWidget*>("testCases");
  auto slow=scenario(cases,"test_wait");
  slow->setCheckState(0,Qt::Unchecked);
  button(probe,"runTests")->click();
  waitForRunner(probe);
  CHECK(scenario(cases,"test_fail")->text(1)=="Failed");
  CHECK(scenario(cases,"test_skip")->text(1)=="Skipped");
  CHECK(probe.findChild<QPlainTextEdit*>("testDetails")->toPlainText().contains("intentional runner failure"));
  auto evidence=button(probe,"testEvidence");
  CHECK(evidence->isEnabled());
  auto html=reportHtml(probe);
  CHECK(html.contains("intentional runner failure") && html.contains("not applicable"));
  QDir artifacts(evidence->property("directory").toString());
  CHECK(artifacts.absolutePath().startsWith(root.absoluteFilePath("build/sil-failures/")));
  CHECK(artifacts.exists("tft.png") && artifacts.exists("state.json") && artifacts.exists("trace.csv"));
  button(probe,"selectFailedTests")->click();
  CHECK(scenario(cases,"test_fail")->checkState(0)==Qt::Checked);
  CHECK(scenario(cases,"test_skip")->checkState(0)==Qt::Unchecked);
  button(probe,"selectNoTests")->click();
  slow->setCheckState(0,Qt::Checked);
  button(probe,"runTests")->click();
  QFile ready(root.filePath("started"));
  CHECK(QTest::qWaitFor([&]{return ready.size()>0;},10000));
  CHECK(ready.open(QIODevice::ReadOnly));
  auto child=OpenProcess(SYNCHRONIZE,FALSE,ready.readAll().toUInt());
  CHECK(child);
  button(probe,"cancelTests")->click();
  waitForRunner(probe);
  CHECK(WaitForSingleObject(child,2000)==WAIT_OBJECT_0);
  CloseHandle(child);
  CHECK(slow->text(1)=="Cancelled");
  CHECK(reportHtml(probe).contains("\"complete\":false"));
  CHECK(probe.findChild<QPlainTextEdit*>("testDetails")->toPlainText()=="Cancelled");
  CHECK(window.runtime().now()==time);
  button(probe,"refreshTests")->click();
  waitForRunner(probe);
  CHECK(scenario(cases,"test_wait")->text(1).isEmpty());
}
