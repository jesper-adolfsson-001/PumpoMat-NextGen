#include "TestRunner.h"
#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QDateTime>
#include <QFileInfo>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLayout>
#include <QPlainTextEdit>
#include <QTextBrowser>
#include <QProgressBar>
#include <QPushButton>
#include <QScreen>
#include <QSplitter>
#include <QTreeWidget>
#include <QUrl>
#include <QUuid>
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace {
enum Role { Node=Qt::UserRole, Result, Description };

QString projectRoot() {
  QDir dir(QCoreApplication::applicationDirPath());
  do {
    if (dir.exists("pumpomat_sil/runner.py")) return dir.absolutePath();
  } while (dir.cdUp());
  return QString::fromUtf8(SIL_PROJECT_ROOT);
}

QString python(const QString& root) {
  const auto local=QDir(root).filePath(".venv/Scripts/python.exe");
  if (QFileInfo::exists(local)) return local;
  if (QFileInfo::exists(SIL_PYTHON)) return SIL_PYTHON;
  return "python.exe";
}

void mark(QTreeWidgetItem* item,const QString& state) {
  item->setText(1,state);
  item->setForeground(1,QColor(state=="Passed" ? "#00684e" : state=="Failed" ? "#b52e35" :
                              state=="Running" ? "#006abe" : state=="Skipped" ? "#915400" : "#536979"));
}

QPushButton* action(QHBoxLayout* row,QString text,QString id) {
  auto b=new QPushButton(text);
  b->setObjectName(id);
  b->setAutoDefault(false);
  row->addWidget(b);
  return b;
}
}

TestRunner::TestRunner(QWidget* parent,QString path)
    : QDialog(parent),root(path.isEmpty() ? projectRoot() : path) {
  setObjectName("testRunner");
  setWindowTitle("PumpoMat  |  Test Runner");
  setWindowFlag(Qt::WindowMaximizeButtonHint);
  setStyleSheet(R"(
    #testRunner {background:#ebf0f3;}
    QLabel {color:#203544; background:transparent;}
    QLabel#heading {font:700 22px "Segoe UI"; color:#102f3d;}
    QLabel#subtitle {font:13px "Segoe UI"; color:#516977;}
    QLabel#caseTitle {font:600 16px "Segoe UI";}
    QLabel#testScreen {background:#132631; border-radius:8px;}
    QTreeWidget {background:white; alternate-background-color:#f3f7f9; color:#203544;
      border:1px solid #cbd9e1; border-radius:6px; outline:none;}
    QTreeWidget::item {height:29px;}
    QTreeWidget::item:selected {background:#d3f4e9; color:#00594c;}
    QHeaderView::section {background:#dce6eb; color:#334e60; border:none;
      font-weight:600; padding:7px;}
    QPushButton#runTests {background:#00796c; color:white;}
    QPushButton#runTests:disabled {background:#91acaa;}
    QPushButton#cancelTests:enabled {color:#a82c35; border-color:#e0b6bb;}
    QProgressBar {background:#d9e3e8; border:0; border-radius:4px;}
    QProgressBar::chunk {background:#00796c; border-radius:4px;}
  )");
  auto outer=new QVBoxLayout(this);
  outer->setContentsMargins(18,16,18,16);
  outer->setSpacing(10);
  auto top=new QHBoxLayout;
  outer->addLayout(top);
  auto heading=new QVBoxLayout;
  top->addLayout(heading,1);
  auto name=new QLabel("Test Runner");
  name->setObjectName("heading");
  heading->addWidget(name);
  auto subtitle=new QLabel("Isolated SIL sessions   /   tests/python");
  subtitle->setObjectName("subtitle");
  subtitle->setToolTip(QDir::toNativeSeparators(root));
  heading->addWidget(subtitle);
  report=action(top,"Open report","openReport");
  report->setEnabled(false);
  connect(report,&QPushButton::clicked,this,[this]{
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(reportPath))) {
      status->setText("Unable to launch the browser. See the report path in Details.");
      details->appendPlainText(QDir::toNativeSeparators(reportPath));
    }
  });
  refresh=action(top,"Refresh","refreshTests");
  run=action(top,"Run selected","runTests");
  cancel=action(top,"Cancel","cancelTests");
  status=new QLabel;
  status->setTextFormat(Qt::PlainText);
  status->setObjectName("testStatus");
  outer->addWidget(status);
  progress=new QProgressBar;
  progress->setTextVisible(false);
  progress->setFixedHeight(7);
  outer->addWidget(progress);

  auto split=new QSplitter;
  split->setChildrenCollapsible(false);
  outer->addWidget(split,1);
  auto list=new QWidget;
  auto left=new QVBoxLayout(list);
  left->setContentsMargins(0,0,6,0);
  auto selection=new QHBoxLayout;
  left->addLayout(selection);
  all=action(selection,"All","selectAllTests");
  none=action(selection,"None","selectNoTests");
  failures=action(selection,"Select failed","selectFailedTests");
  selection->addStretch();
  tree=new QTreeWidget;
  tree->setObjectName("testCases");
  tree->setHeaderLabels({"Scenario","Result","Time"});
  tree->setAlternatingRowColors(true);
  tree->setMinimumWidth(370);
  tree->header()->setStretchLastSection(false);
  tree->header()->setSectionResizeMode(0,QHeaderView::Stretch);
  tree->setColumnWidth(1,92);
  tree->setColumnWidth(2,74);
  left->addWidget(tree,3);
  description=new QTextBrowser;
  description->setObjectName("testDescription");
  description->setStyleSheet("background:white;color:#17364a;border:1px solid #cad9e3;padding:5px;");
  left->addWidget(description,2);
  split->addWidget(list);

  auto info=new QWidget;
  info->setMinimumWidth(330);
  auto right=new QVBoxLayout(info);
  right->setContentsMargins(6,0,0,0);
  title=new QLabel("Scenario details");
  title->setObjectName("caseTitle");
  title->setTextFormat(Qt::PlainText);
  title->setWordWrap(true);
  title->setMaximumHeight(60);
  right->addWidget(title);
  preview=new QLabel;
  preview->setObjectName("testScreen");
  preview->setAlignment(Qt::AlignCenter);
  preview->setFixedHeight(268);
  preview->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
  right->addWidget(preview);
  caption=new QLabel;
  caption->setTextFormat(Qt::PlainText);
  caption->setAlignment(Qt::AlignCenter);
  right->addWidget(caption);
  details=new QPlainTextEdit;
  details->setReadOnly(true);
  details->setObjectName("testDetails");
  right->addWidget(details,1);
  evidence=new QPushButton("Open evidence folder");
  evidence->setObjectName("testEvidence");
  evidence->setAutoDefault(false);
  right->addWidget(evidence);
  split->addWidget(info);
  split->setSizes({620,370});
  resize(QSize(1060,720).boundedTo(screen()->availableGeometry().size()-QSize(40,80)));

  connect(all,&QPushButton::clicked,this,[this]{selectRows(true);});
  connect(none,&QPushButton::clicked,this,[this]{selectRows(false);});
  connect(failures,&QPushButton::clicked,this,[this]{selectRows(true,true);});
  connect(refresh,&QPushButton::clicked,this,[this]{start(true);});
  connect(run,&QPushButton::clicked,this,[this]{start(false);});
  connect(cancel,&QPushButton::clicked,this,&TestRunner::stop);
  connect(tree,&QTreeWidget::itemChanged,this,&TestRunner::controls);
  connect(tree,&QTreeWidget::currentItemChanged,this,&TestRunner::inspect);
  connect(evidence,&QPushButton::clicked,this,[this]{
    const auto path=evidence->property("directory").toString();
    if (QFileInfo(path).isDir()) QDesktopServices::openUrl(QUrl::fromLocalFile(path));
  });
  worker.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args){
    args->flags|=CREATE_NO_WINDOW;
  });
  connect(&worker,&QProcess::readyReadStandardOutput,this,&TestRunner::drain);
  connect(&worker,&QProcess::readyReadStandardError,this,[this]{
    diagnostics=(diagnostics+QString::fromUtf8(worker.readAllStandardError())).right(32000);
  });
  connect(&worker,&QProcess::finished,this,[this](int code,QProcess::ExitStatus exit){
    finish(exit==QProcess::NormalExit ? code : -1);
  });
  connect(&worker,&QProcess::errorOccurred,this,[this](QProcess::ProcessError error){
    if (error==QProcess::FailedToStart) {
      diagnostics=worker.errorString();
      finish(-1);
    }
  });
  inspect();
  start(true);
}

TestRunner::~TestRunner() {
  stop();
  if (worker.state()!=QProcess::NotRunning) worker.waitForFinished(2000);
}

void TestRunner::reject() {
  stop();
  QDialog::reject();
}

void TestRunner::stop() {
  if (!job) return;
  cancelled=true;
  cancel->setEnabled(false);
  // The job includes the actual interpreter behind the Windows venv launcher
  // and any SIL engines created by it. Other test runs are independent.
  TerminateJobObject(job,130);
  worker.kill();
}

void TestRunner::controls() {
  int count=0;
  bool hasFailed=false;
  for (auto item:rows) {
    if (item->checkState(0)==Qt::Checked) ++count;
    hasFailed|=item->text(1)=="Failed";
  }
  run->setText(QString("Run selected (%1)").arg(count));
  run->setEnabled(!job && count);
  refresh->setEnabled(!job);
  all->setEnabled(!job && !rows.isEmpty());
  none->setEnabled(!job && !rows.isEmpty());
  failures->setEnabled(!job && hasFailed);
  cancel->setEnabled(job && !cancelled);
}

void TestRunner::selectRows(bool checked,bool failedOnly) {
  QSignalBlocker blocker(tree);
  for (auto item:rows)
    item->setCheckState(0,checked && (!failedOnly || item->text(1)=="Failed") ? Qt::Checked : Qt::Unchecked);
  controls();
}

void TestRunner::start(bool discover) {
  if (job) return;
  collecting=discover;
  received=cancelled=false;
  diagnostics.clear();
  reportError.clear();
  reportPath.clear();
  report->setEnabled(false);
  report->setToolTip({});
  buffer.clear();
  pending.clear();
  passed=failed=skipped=0;
  firstFailure=nullptr;
  const auto engine=QCoreApplication::applicationDirPath()+"/pumpomat_engine.exe";
  if (!QFileInfo::exists(engine)) {
    status->setText("Build pumpomat_engine.exe beside the simulator, then refresh.");
    controls();
    return;
  }
  const auto name="Local\\PumpoMat-"+QUuid::createUuid().toString(QUuid::WithoutBraces);
  job=CreateJobObjectW(nullptr,reinterpret_cast<LPCWSTR>(name.utf16()));
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
  limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
  if (!job || !SetInformationJobObject(job,JobObjectExtendedLimitInformation,&limits,sizeof(limits))) {
    if (job) CloseHandle(job);
    job=nullptr;
    status->setText("Windows could not create an isolated test job.");
    controls();
    return;
  }
  QJsonObject request{{"job",name},{"engine",engine}};
  if (discover) {
    rows.clear();
    tree->clear();
    status->setText("Discovering pytest scenarios...");
    progress->setRange(0,0);
  } else {
    QSignalBlocker blocker(tree);
    for (auto it=rows.cbegin();it!=rows.cend();++it) {
      auto item=it.value();
      if (item->checkState(0)!=Qt::Checked) continue;
      pending.insert(it.key());
      item->setData(0,Result,QVariant());
      item->setText(2,"");
      mark(item,"Queued");
    }
    total=pending.size();
    request["ids"]=QJsonArray::fromStringList(pending.values());
    const auto stamp=QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss-zzz");
    reportPath=QDir(root).filePath("build/sil-reports/run-"+stamp+"-"+name.right(8)+".html");
    request["report"]=reportPath;
    status->setText(QString("Starting %1 scenarios...").arg(total));
    progress->setRange(0,total);
    progress->setValue(0);
  }
  inspect();
  controls();
  worker.setWorkingDirectory(root);
  auto env=QProcessEnvironment::systemEnvironment();
  env.insert("PYTHONIOENCODING","utf-8");
  env.insert("PUMPOMAT_ENGINE",engine);
  worker.setProcessEnvironment(env);
  worker.start(python(root),{"-u","-m","pumpomat_sil.runner"});
  worker.write(QJsonDocument(request).toJson(QJsonDocument::Compact)+"\n");
  worker.closeWriteChannel();
}

void TestRunner::drain() {
  buffer+=worker.readAllStandardOutput();
  while (true) {
    auto index=buffer.indexOf('\n');
    if (index<0) break;
    auto line=buffer.left(index);
    buffer.remove(0,index+1);
    if (line.startsWith("@sil ")) handle(QJsonDocument::fromJson(line.mid(5)).object());
  }
}

void TestRunner::handle(const QJsonObject& message) {
  const auto event=message["event"].toString();
  if (cancelled) return;
  if (event=="report_error") {
    reportError=message["message"].toString();
    return;
  }
  if (event=="collection") {
    received=true;
    const auto descriptions=message["descriptions"].toObject();
    QSignalBlocker blocker(tree);
    if (!collecting) {
      for (const auto& value:message["ids"].toArray()) {
        auto id=value.toString();
        if (auto item=rows.value(id)) item->setData(0,Description,descriptions.value(id).toObject());
      }
      inspect();
      return;
    }
    QHash<QString,QTreeWidgetItem*> groups;
    for (const auto& value:message["ids"].toArray()) {
      auto id=value.toString();
      auto file=id.section("::",0,0);
      auto& group=groups[file];
      if (!group) {
        group=new QTreeWidgetItem(tree,{QFileInfo(file).fileName()});
        auto font=tree->font();
        font.setBold(true);
        group->setFont(0,font);
        group->setFlags(group->flags()|Qt::ItemIsAutoTristate|Qt::ItemIsUserCheckable);
        group->setExpanded(true);
        group->setToolTip(0,file);
      }
      auto item=new QTreeWidgetItem(group,{id.section("::",1)});
      item->setData(0,Node,id);
      item->setData(0,Description,descriptions.value(id).toObject());
      item->setToolTip(0,id);
      item->setCheckState(0,Qt::Checked);
      rows.insert(id,item);
    }
    return;
  }
  const auto id=message["id"].toString();
  if (!pending.contains(id)) return;
  auto item=rows.value(id);
  if (event=="start") {
    mark(item,"Running");
    tree->scrollToItem(item);
    if (pending.size()==total) {
      tree->setCurrentItem(item);
      inspect();
    }
  } else if (event=="result") {
    const auto outcome=message["outcome"].toString();
    if (outcome=="Passed") ++passed;
    else if (outcome=="Skipped") ++skipped;
    else if (outcome=="Failed") {
      if (!failed) firstFailure=item;
      ++failed;
    }
    else return;
    pending.remove(id);
    item->setData(0,Result,message);
    item->setText(2,QString::number(message["duration"].toDouble(),'f',2)+" s");
    mark(item,outcome);
    progress->setValue(total-pending.size());
    status->setText(QString("%1 / %2 complete     %3 passed     %4 failed     %5 skipped")
      .arg(progress->value()).arg(total).arg(passed).arg(failed).arg(skipped));
    if (tree->currentItem()==item) inspect();
    else tree->setCurrentItem(item);
  }
}

void TestRunner::finish(int code) {
  drain();
  diagnostics+=QString::fromUtf8(worker.readAllStandardError());
  if (job) CloseHandle(job);
  job=nullptr;
  if (collecting) {
    progress->setRange(0,1);
    progress->setValue(0);
  }
  for (const auto& id:pending) mark(rows.value(id),cancelled ? "Cancelled" : "Error");
  if (cancelled) {
    if (collecting) {
      rows.clear();
      tree->clear();
    }
    inspect();
    status->setText(QString("Cancelled. %1 completed, %2 cancelled.").arg(passed+failed+skipped).arg(pending.size()));
  } else if (!received || (code!=0 && !(code==1 && failed)) || !pending.isEmpty()) {
    status->setText("Runner error. Check details and use Refresh to rediscover tests.");
    if (collecting) {
      rows.clear();
      tree->clear();
    }
    const bool missingPython=code==-1 || diagnostics.contains("No module named pytest");
    details->setPlainText((missingPython ? "Check Python and run uv sync --locked in the software folder.\n\n" : QString())+diagnostics);
  } else if (collecting) {
    status->setText(QString("%1 scenarios available. Check individual tests or entire files.").arg(rows.size()));
    if (tree->topLevelItemCount()) tree->setCurrentItem(tree->topLevelItem(0)->child(0));
  } else if (failed) {
    tree->setCurrentItem(firstFailure);
  }
  pending.clear();
  if (!reportError.isEmpty()) {
    status->setText(status->text()+"    Report unavailable");
    details->appendPlainText(reportError);
  } else if (!reportPath.isEmpty() && QFileInfo(reportPath).isFile()) {
    report->setToolTip(QDir::toNativeSeparators(reportPath));
    report->setEnabled(true);
  }
  controls();
}

void TestRunner::inspect() {
  auto item=tree->currentItem();
  const auto info=item ? item->data(0,Description).toJsonObject() : QJsonObject{};
  QString html;
  auto section=[&](const char* key,const char* label) {
    const auto body=info.value(key).toString();
    if (!body.isEmpty())
      html+=QString("<p style='margin:0 0 8px'><b style='color:#00695e'>%1</b><br>%2</p>")
                .arg(label,body.toHtmlEscaped());
  };
  section("precondition","Precondition");
  section("execution","Execution");
  section("expected","Expected result");
  description->setHtml(html);
  description->setVisible(!html.isEmpty());
  auto result=item ? item->data(0,Result).toJsonObject() : QJsonObject{};
  title->setText(item ? item->text(0) : "Scenario details");
  title->setToolTip(item ? item->data(0,Node).toString() : QString());
  preview->clear();
  preview->hide();
  caption->clear();
  caption->hide();
  QPixmap frame;
  if (frame.loadFromData(QByteArray::fromBase64(result["png"].toString().toLatin1()),"PNG")) {
    preview->setPixmap(frame.scaled(320,256,Qt::KeepAspectRatio,Qt::FastTransformation));
    preview->show();
    caption->setText(QString("TFT   /   %1 s simulated").arg(result["timeUs"].toDouble()/1e6,0,'f',3));
    caption->show();
  }
  auto text=result["detail"].toString();
  if (text.isEmpty()) text=item && !item->text(1).isEmpty() ? item->text(1) : "Select a scenario to inspect its result.";
  if (result.contains("summary")) text+="\n\n"+result["summary"].toString();
  if (result.contains("previewError")) text+="\n"+result["previewError"].toString();
  details->setPlainText(text);
  const auto dir=result["evidence"].toString();
  evidence->setProperty("directory",dir);
  evidence->setToolTip(dir);
  evidence->setEnabled(!dir.isEmpty() && QFileInfo(dir).isDir());
}
