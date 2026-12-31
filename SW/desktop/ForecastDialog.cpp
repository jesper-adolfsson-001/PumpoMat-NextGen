#include "Window.h"
#include "PumpoMat.h"
#include <QLineEdit>
#include "OpenMeteo.h"
#include <QCheckBox>
#include "Dropdown.h"
#include <QDateTime>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QFormLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <cmath>

namespace {
QString stamp(qint64 seconds) {
  return seconds>0 ? QDateTime::fromSecsSinceEpoch(seconds,Qt::UTC).toString("dd MMM HH:mm:ss") : "-";
}
}

// Only an explicit, versioned consent record enables external traffic.
// Keep it separate from firmware settings, coordinates and replay data.
namespace {
const QByteArray liveSources[]={"live-v1-router","live-v1-online","live-v1-offline"};
}

void Window::restoreForecast(const QString& settingsDir) {
  if (settingsDir.isEmpty()) return;
  forecastPath=QDir(settingsDir).filePath("forecast-source.txt");
  QFile file(forecastPath);
  if (!file.open(QIODevice::ReadOnly)) return;
  const auto saved=file.read(64);
  for (int i=0;i<3;++i) {
    if (saved!=liveSources[i]) continue;
    sim.forecast.link=static_cast<sil::VirtualForecast::Link>(i);
    sim.forecast.useLive();
    startForecastClient();
    return;
  }
}

bool Window::saveForecastSource(bool live,int connection) {
  if (forecastPath.isEmpty() || connection<0 || connection>=3) return false;
  if (!live) return !QFile::exists(forecastPath) || QFile::remove(forecastPath);
  QSaveFile file(forecastPath);
  const auto& choice=liveSources[connection];
  return file.open(QIODevice::WriteOnly) && file.write(choice)==choice.size() && file.commit();
}

void Window::startForecastClient() {
  // One client per simulator, even when the forecast window is never opened.
  if (forecastTimer.isActive()) return;
  auto client=new sil::OpenMeteo(this);
  connect(&forecastTimer,&QTimer::timeout,client,[this,client]{client->poll(sim);});
  forecastTimer.start(100);
}

void Window::openForecast() {
  if (forecastDialog) {
    forecastDialog->showNormal();
    forecastDialog->raise();
    return;
  }
  auto d=forecastDialog=new QDialog(this);
  d->setObjectName("forecastDialog");
  d->setProperty("settings",true);
  d->setWindowTitle("PumpoMat / Weather forecast");
  auto form=new QFormLayout(d);
  form->setContentsMargins(20,18,20,18);
  form->setSpacing(10);
  form->addRow(new QLabel("Location mode uses the time zone from live forecasts."));
  auto mode=makeDropdown("forecastSource");
  mode->addItems({"Simulated hourly rain","Live / Open-Meteo"});
  mode->setCurrentIndex(sim.forecast.live() ? 1 : 0);
  form->addRow("Source",mode);
  auto notice=new QLabel("Live requests send your saved coordinates to Open-Meteo.<br>"
                         "Source and connection are restored on restart. Use 1x and current time.<br>"
                         "Weather data by <a href='https://open-meteo.com/'>Open-Meteo</a>"
                         " &nbsp; <a href='https://creativecommons.org/licenses/by/4.0/'>CC BY 4.0</a>");
  notice->setOpenExternalLinks(true);
  form->addRow(notice);
  auto anchor=makeDropdown("forecastAnchor");
  anchor->addItems({"Next whole hour","First whole hour at or after next watering"});
  form->addRow("Hour zero",anchor);
  auto instructions=new QLabel("One row per wet hour. Leave blank for dry weather.<br>"
                               "<b>Hour offset, rain (mm), showers (mm), probability (%)</b>");
  form->addRow(instructions);
  auto rows=new QPlainTextEdit("0, 5, 0, 80");
  rows->setObjectName("forecastRows");
  rows->setMaximumHeight(100);
  form->addRow(rows);
  auto daily=new QLineEdit;
  daily->setObjectName("forecastEt0");
  daily->setStyleSheet("background:white;color:#203544;padding:4px;");
  daily->setPlaceholderText("2.1, 2.7, 3.2, 4.1, 3.8, 3.5, 2.6");
  form->addRow("Daily ET₀ (mm)",daily);
  auto order=new QLabel("Seven days ending yesterday, oldest first. Blank tests fallback.");
  form->addRow(order);
  auto link=makeDropdown("forecastLink");
  link->addItems({"Follow virtual router","Force online","Force offline"});
  link->setCurrentIndex(int(sim.forecast.link));
  form->addRow("Connection",link);
  auto delay=new QSpinBox;
  delay->setRange(0,600000);
  delay->setSuffix(" ms");
  form->addRow("Response delay",delay);
  auto fail=new QCheckBox("Simulate failed responses");
  form->addRow("",fail);
  auto apply=new QPushButton("Apply and refresh");
  apply->setObjectName("applyForecast");
  auto refresh=new QPushButton("Refresh active source");
  apply->setAutoDefault(false);
  refresh->setAutoDefault(false);
  refresh->setObjectName("refreshForecast");
  form->addRow(apply,refresh);
  auto info=new QLabel("Applying fixes the hour times until you apply again.");
  form->addRow(info);
  auto summary=new QLabel;
  summary->setObjectName("forecastSummary");
  form->addRow(summary);
  auto showSource=[=]{
    const bool live=mode->currentIndex()==1;
    form->setRowVisible(notice,live);
    refresh->setEnabled(live==sim.forecast.live() && link->currentIndex()==int(sim.forecast.link));
    form->setRowVisible(anchor,!live);
    form->setRowVisible(instructions,!live);
    form->setRowVisible(rows,!live);
    form->setRowVisible(daily,!live);
    form->setRowVisible(order,!live);
    form->setRowVisible(delay,!live);
    form->setRowVisible(fail,!live);
    apply->setText(live ? "Apply live forecast" : "Apply and refresh");
    info->setText(sim.forecast.live() ? "Apply Simulated to stop live requests and forget permission." :
                  live ? "Select Apply live forecast to review and allow location sharing." :
                         "Applying fixes the hour times until you apply again.");
    d->adjustSize();
  };
  connect(mode,&QComboBox::currentIndexChanged,d,showSource);
  connect(link,&QComboBox::currentIndexChanged,d,showSource);
  showSource();
  connect(apply,&QPushButton::clicked,d,[=]{
    if (mode->currentIndex()==1) {
      auto& source=sim.forecast;
      if (!source.live()) {
        QMessageBox permission(QMessageBox::Question,"Allow live forecasts?",
            "Allow PumpoMat to send your saved location to Open-Meteo for forecasts, ET₀ and automatic time zone detection?",
            QMessageBox::Cancel,d);
        permission.setInformativeText("Connection: "+link->currentText()+
            "\nThis applies now and on future launches. Apply Simulated hourly rain to revoke permission.");
        auto allow=permission.addButton("Allow and remember",QMessageBox::AcceptRole);
        allow->setObjectName("allowForecast");
        permission.setDefaultButton(QMessageBox::Cancel);
        permission.exec();
        if (permission.clickedButton()!=allow) return;
      }
      if (!saveForecastSource(true,link->currentIndex())) {
        info->setText("Could not save the source. Previous settings still apply.");
        return;
      }
      startForecastClient();
      source.link=static_cast<sil::VirtualForecast::Link>(link->currentIndex());
      source.useLive();
      source.request();
      showSource();
      return;
    }
    const auto now=sim.network().utc;
    const auto base=anchor->currentIndex() ? (sim.nextWateringUtc()+3599)/3600*3600 : (now/3600+1)*3600;
    if (now<=0 || base<=0) {
      info->setText("Set the clock and check the selected schedule.");
      return;
    }
    std::vector<sil::ForecastHour> timeline;
    int previous=-1;
    for (const auto& line:rows->toPlainText().split('\n')) {
      if (line.trimmed().isEmpty()) continue;
      const auto parts=line.split(',');
      bool a,b,c,e;
      const int offset=parts.value(0).toInt(&a);
      const double rain=parts.value(1).toDouble(&b),showers=parts.value(2).toDouble(&c);
      const int pop=parts.value(3).toInt(&e);
      if (parts.size()!=4 || !a || !b || !c || !e || offset<=previous || offset>500 ||
          !(rain>=0 && rain<=999 && showers>=0 && showers<=999) || pop<0 || pop>100) {
        info->setText("Use increasing hours 0-500, mm 0-999 and probability 0-100.");
        return;
      }
      previous=offset;
      timeline.push_back({base+offset*3600,int(std::round(rain*1000)),int(std::round(showers*1000)),pop});
    }
    auto& source=sim.forecast;
    std::vector<sil::VirtualEt0::Sample> samples;
    if (!daily->text().trimmed().isEmpty()) {
      const auto today=sim.network().localTime(now)/86400;
      const auto parts=daily->text().split(',');
      if (parts.size()!=7 || today<=7) {
        info->setText("Check the clock and enter seven daily ET₀ values.");
        return;
      }
      for (const auto& part:parts) {
        bool ok=false;
        const double mm=part.toDouble(&ok);
        if (!ok || !(mm>=0 && mm<=655.35)) {
          info->setText("Each ET₀ value must be between 0 and 655.35 mm.");
          return;
        }
        samples.push_back({uint32_t(today-7+samples.size()),uint16_t(std::round(mm*100))});
      }
    }
    const bool forgotten=saveForecastSource(false,link->currentIndex());
    source.configure(std::move(timeline));
    source.link=static_cast<sil::VirtualForecast::Link>(link->currentIndex());
    source.fail=fail->isChecked();
    source.latencyMs=delay->value();
    source.et0.configure(std::move(samples),sim.network().zoneName(),sim.savedMeters().weather,source.latencyMs);
    source.request();
    showSource();
    info->setText(forgotten ? "Hour zero fixed at "+stamp(base)+" UTC" :
                  "Live stopped for now. Could not clear permission for restart.");
  });
  connect(refresh,&QPushButton::clicked,d,[this]{sim.forecast.request();});
  auto timer=new QTimer(d);
  auto updateStatus=[this,summary]{
    const auto& s=sim.forecast;
    const auto depth=s.rainUm<0 ? QString("--") : QString::number(s.rainUm/1000.0,'f',2);
    QString weekly;
    if (auto app=sim.scheduleController()) {
      const auto& cfg=app->forecastSettings();
      const auto t=app->weeklyTarget(cfg);
      weekly=t.source==pumpomat::Et0Target::Manual ? "Manual" :
             t.source==pumpomat::Et0Target::Fallback ? "Fallback (no complete week)" :
             QString("7-day ET₀ %1 mm").arg(t.total100/100.0,0,'f',2);
      weekly+=cfg.weekly.depth ? QString(" · %1 mm/week").arg(t.target/10.0,0,'f',1) :
                                 QString(" · %1 L/week").arg(t.target);
      if (t.capped) weekly+=" (capped)";
      const auto dose=app->previewSchedule(cfg);
      if (dose.day) weekly+=QString(" · Base %1 L").arg(dose.nominalLitres);
    }
    summary->setText(QString("<b>%1 &nbsp; / &nbsp; %2 mm</b> &nbsp; %3 UTC<br>"
      "Requests %4 &nbsp; OK %5 &nbsp; Failed %6 &nbsp; Last trigger %7<br>"
      "Updated %8 &nbsp; Next regular attempt %9 UTC")
      .arg(QString(s.live() ? "Live / " : "Sim / ")+s.ui.state).arg(depth).arg(stamp(sim.network().utc)).arg(s.requests).arg(s.successes)
      .arg(s.failures).arg(s.reason).arg(stamp(s.updated)).arg(stamp(s.nextRefresh))+"<br>"+weekly);
  };
  connect(timer,&QTimer::timeout,d,updateStatus);
  updateStatus();
  timer->start(250);
  d->show();
}
