#include "Window.h"
#include "OpenMeteo.h"
#include <QCheckBox>
#include "Dropdown.h"
#include <QDateTime>
#include <QDialog>
#include <QFormLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <cmath>

namespace {
QString stamp(qint64 seconds) {
  return seconds>0 ? QDateTime::fromSecsSinceEpoch(seconds,Qt::UTC).toString("dd MMM HH:mm:ss") : "-";
}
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
  form->addRow(new QLabel("Enable and save Open-Meteo in Setup. Tank rain is independent."));
  auto mode=makeDropdown("forecastSource");
  mode->addItems({"Simulated hourly rain","Live / Open-Meteo"});
  form->addRow("Source",mode);
  auto notice=new QLabel("Live requests send your saved coordinates to Open-Meteo.<br>"
                         "Use current time at 1x speed. Live mode ends when you exit.<br>"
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
  auto link=makeDropdown("forecastLink");
  link->addItems({"Follow virtual router","Force online","Force offline"});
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
  form->addRow(apply,refresh);
  auto info=new QLabel("Applying fixes the hour times until you apply again.");
  form->addRow(info);
  auto summary=new QLabel;
  form->addRow(summary);
  auto showSource=[=]{
    const bool live=mode->currentIndex()==1;
    form->setRowVisible(notice,live);
    form->setRowVisible(anchor,!live);
    form->setRowVisible(instructions,!live);
    form->setRowVisible(rows,!live);
    form->setRowVisible(delay,!live);
    form->setRowVisible(fail,!live);
    apply->setText(live ? "Apply live forecast" : "Apply and refresh");
    info->setText(live ? "Apply to use the PC internet connection when online." :
                         "Applying fixes the hour times until you apply again.");
    d->adjustSize();
  };
  connect(mode,&QComboBox::currentIndexChanged,d,showSource);
  showSource();
  auto client=new sil::OpenMeteo(d);
  auto networkTimer=new QTimer(d);
  connect(networkTimer,&QTimer::timeout,d,[this,client]{client->poll(sim);});
  networkTimer->start(100);
  connect(apply,&QPushButton::clicked,d,[=]{
    if (mode->currentIndex()==1) {
      auto& source=sim.forecast;
      source.link=static_cast<sil::VirtualForecast::Link>(link->currentIndex());
      source.useLive();
      source.request();
      info->setText("Live selected. Apply Simulated to stop live requests.");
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
    source.configure(std::move(timeline));
    source.link=static_cast<sil::VirtualForecast::Link>(link->currentIndex());
    source.fail=fail->isChecked();
    source.latencyMs=delay->value();
    source.request();
    info->setText("Hour zero fixed at "+stamp(base)+" UTC");
  });
  connect(refresh,&QPushButton::clicked,d,[this]{sim.forecast.request();});
  auto timer=new QTimer(d);
  auto updateStatus=[this,summary]{
    const auto& s=sim.forecast;
    const auto depth=s.rainUm<0 ? QString("--") : QString::number(s.rainUm/1000.0,'f',2);
    summary->setText(QString("<b>%1 &nbsp; / &nbsp; %2 mm</b> &nbsp; %3 UTC<br>"
      "Requests %4 &nbsp; OK %5 &nbsp; Failed %6 &nbsp; Last trigger %7<br>"
      "Updated %8 &nbsp; Next regular attempt %9 UTC")
      .arg(QString(s.live() ? "Live / " : "Sim / ")+s.ui.state).arg(depth).arg(stamp(sim.network().utc)).arg(s.requests).arg(s.successes)
      .arg(s.failures).arg(s.reason).arg(stamp(s.updated)).arg(stamp(s.nextRefresh)));
  };
  connect(timer,&QTimer::timeout,d,updateStatus);
  updateStatus();
  timer->start(250);
  d->show();
}
