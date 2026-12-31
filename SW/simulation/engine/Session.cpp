#include "Session.h"
#include "Lab.h"
#include <QJsonArray>
#include <QDate>
#include <QJsonDocument>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace sil {
namespace {
QString imageName(const QJsonObject& args) {
  const auto name=args.value("nvm").toString();
  if (name.trimmed().isEmpty() || name.size()>64)
    throw RequestError{"invalid_argument","nvm requires a name of 1 to 64 characters"};
  return name;
}

void fields(const QJsonObject& obj,std::initializer_list<QString> allowed) {
  for (auto it=obj.begin();it!=obj.end();++it)
    if (std::find(allowed.begin(),allowed.end(),it.key())==allowed.end())
      throw RequestError{"invalid_argument","Unexpected field: "+it.key()};
}

double number(const QJsonObject& obj,const QString& name,double low,double high,bool integer=false) {
  const auto value=obj.value(name);
  const double n=value.toDouble();
  if (!value.isDouble() || !std::isfinite(n) || n<low || n>high || (integer && n!=std::floor(n)))
    throw RequestError{"invalid_argument",QString("%1 requires %2 in [%3, %4]").arg(name,
      integer ? "an integer" : "a number").arg(low).arg(high)};
  return n;
}

void setCalendar(Runtime& r,const QJsonObject& args) {
  const auto zone=args.value("zone");
  if (!zone.isUndefined() && zone!="UTC" && zone!="Europe/Stockholm")
    throw RequestError{"invalid_argument","zone must be UTC or Europe/Stockholm"};
  const auto utc=qint64(number(args,"utc",0,4102444799.0,true));
  if (!zone.isUndefined()) r.network().stockholm=zone=="Europe/Stockholm";
  r.setClock(utc,true);
}
}

Session::Session() { reset({}); }

void Session::reset(const QJsonObject& args) {
  fields(args,{"initialL","rainLpm","settings","rainMm","nvm","utc","zone","physics","thresholds"});
  auto tank=tankConfig(args);
  if (args.contains("initialL")) tank.initial=number(args,"initialL",0,tank.capacity);
  const double rain=args.contains("rainLpm") ? number(args,"rainLpm",0,100000) : 0;
  // Runtime::reset keeps virtual NVM. A new test must start with a fresh owner.
  auto display=std::make_unique<Frame>();
  auto next=std::make_unique<Runtime>(display.get());
  next->retainExternalClock(true);
  next->configurePower(powerConfig(args));
  auto calendar=args;
  if (!calendar.contains("utc")) calendar["utc"]=0;
  setCalendar(*next,calendar);
  NvmImage seed;
  if (args.contains("nvm")) {
    if (args.contains("settings") || args.contains("rainMm"))
      throw RequestError{"invalid_argument","Choose saved NVM or fresh settings and rain credit"};
    const auto name=imageName(args);
    if (!images.contains(name)) throw RequestError{"unknown_nvm","No saved NVM named "+name};
    seed=images.value(name);
  } else if (args.contains("settings") || args.contains("rainMm")) {
    if (args.contains("settings") && !args.value("settings").isObject())
      throw RequestError{"invalid_argument","settings must be an object"};
    const auto mm=args.contains("rainMm") ? number(args,"rainMm",0,999.9) : 0;
    seed.seed(args.value("settings").toObject(),mm,next->network().utc);
  }
  next->configureMeters(seed.meters);
  next->configureAlerts(seed.alerts);
  next->savedStats()=seed.stats;
  next->startWater(tank);
  next->setRain(rain);
#ifdef SIL_WEATHER_FIXTURE
  fixture.reset();
#endif
  runtime=std::move(next);
  frame=std::move(display);
  recorder.begin(*runtime,{},[this]{ return snapshot(); });
}

QJsonObject Session::snapshot() const {
  const auto& r=*runtime;
  const auto& tank=*r.water();
  const auto& s=r.forecast;
  const auto& settings=r.savedMeters();
  const auto& clock=r.network();
  const auto local=clock.localTime(clock.utc);
  const auto today=clock.utc>0 && local>0 ? uint32_t(local/86400) : 0;
  const auto et=pumpomat::weeklyEt0(settings.weekly,settings.weather,settings.et0,today,
                                  s.live() ? s.liveWeek() : s.et0.week());
  const auto& w=r.water()->state();
  // Share the firmware status contract with the local controller dashboard.
  char json[2048];
  r.network().status(json,sizeof(json));
  const auto status=QJsonDocument::fromJson(json);
  if (!status.isObject()) throw std::runtime_error("Invalid firmware status");
  return {
    {"loops",qint64(r.loops())},{"utcUs",qint64(r.calendarUs())},
    {"firmware",status.object()},
    {"hardware",hardwareState(r)},
    {"weather",QJsonObject{
      {"et0Source",et.source==pumpomat::Et0Target::Calculated ? "calculated" :
                   et.source==pumpomat::Et0Target::Fallback ? "fallback" : "manual"},
      {"et0Total100",et.source==pumpomat::Et0Target::Calculated ? int(et.total100) : -1},
      {"et0Target10",settings.weekly.depth ? int(et.target) : -1},{"et0Capped",et.capped},
      {"et0Revision",qint64(s.et0.revision)},{"et0Requests",qint64(s.live() ? s.et0Requests : s.et0.requests)},
      {"et0Busy",s.live() ? s.et0Ticket()!=0 : s.et0.busy},
      {"state",s.ui.state},{"reason",s.reason},{"connected",s.connected()},{"busy",s.busy},
      {"requests",int(s.requests)},{"successes",int(s.successes)},{"failures",int(s.failures)},
      {"updatedUtc",qint64(s.updated)},{"nextRefreshUtc",qint64(s.nextRefresh)},
      {"rainUm",qint64(s.rainUm)},{"nextForecastMl",qint64(r.network().forecast.forecastUl/1000)}}},
    {"water",QJsonObject{
      {"capacityL",tank.config().capacity},{"lowL",tank.config().low},{"highL",tank.config().high},
      {"pumpRateLpm",tank.pumpRate()},{"inletRateLpm",tank.inletRate()},{"leakRateLpm",tank.leakRate()},
      {"leakLpm",w.leak},{"leakedL",w.leaked},{"spillLpm",w.spill},{"starting",w.starting},
      {"volumeL",w.volume},{"inletLpm",w.inlet},{"outletLpm",w.outlet},{"rainLpm",w.rain},
      {"suppliedL",w.supplied},{"pumpedL",w.pumped},{"collectedL",w.collected},
      {"overflowL",w.overflow},{"dry",w.dry},{"lowClosed",w.lowClosed},{"highClosed",w.highClosed}}}
  };
}

QJsonObject Session::dispatch(const QString& cmd,const QJsonObject& args) {
  if (done) throw RequestError{"closed","Session has ended"};
  if (cmd=="hello") {
    fields(args,{});
    return {{"commands",QJsonArray{
#ifdef SIL_WEATHER_FIXTURE
      "forecast_fixture",
#endif
      "hello","reset","boot","status","step","advance","forecast","et0","rain","press","water","stop","clock","power_cycle","nvm","stats","inject","clear_faults","control","record","trace","screenshot","quit"}}};
  }
  if (cmd=="quit") {
    fields(args,{});
    done=true;
    return {};
  }
  if (cmd=="reset") {
    reset(args);
    return snapshot();
  }
  auto& r=*runtime;
  if (cmd=="record") {
    fields(args,{"events","samples","periodUs","capacity"});
    recorder.begin(r,args,[this]{ return snapshot(); });
    return snapshot();
  }
  if (cmd=="trace") {
    fields(args,{"stop"});
    if (args.contains("stop") && !args.value("stop").isBool())
      throw RequestError{"invalid_argument","stop must be boolean"};
    return recorder.trace(r,args.value("stop").toBool());
  }
  if (cmd=="screenshot") {
    fields(args,{});
    return {{"width",160},{"height",128},{"format","rgb565le"},
            {"pixels",QString::fromLatin1(frame->pixels.toBase64())},
            {"labels",QJsonArray::fromStringList(frame->labels)},{"revision",qint64(frame->revision)}};
  }
  if (cmd=="stats") {
    fields(args,{"period","day"});
    const auto& clock=r.network();
    if (clock.utc<=0) throw RequestError{"not_ready","Statistics need a synchronized clock"};
    const auto today=uint32_t((clock.utc+clock.offsetMinutes()*60)/86400);
    const auto day=args.contains("day") ? uint32_t(number(args,"day",1,today,true)) : today;
    const auto period=args.value("period").toString();
    auto& storage=r.savedStats();
    pumpomat::StatsHistory history(storage,r.savedMeters().rain.policy.waterArea10);
    pumpomat::StatsTotals t;
    pumpomat::StatsResult result;
    if (!args.contains("period") || period=="day") result=history.period(today,day,pumpomat::StatsPeriod::Day,t);
    else if (period=="week" || period=="month" || period=="year") {
      using pumpomat::StatsPeriod;
      result=history.period(today,day,period=="week" ? StatsPeriod::Week :
                            period=="month" ? StatsPeriod::Month : StatsPeriod::Year,t);
    } else throw RequestError{"invalid_argument","Choose day, week, month or year"};
    if (result==pumpomat::StatsResult::Invalid)
      throw RequestError{"invalid_argument","Period outside retained statistics"};
    if (result!=pumpomat::StatsResult::Ok)
      throw RequestError{"storage_error","Cannot read statistics history"};
    QJsonObject values{{"active_days",int(t.activeDays)},{"saved_permille",t.savedPermille()},
                       {"writes",qint64(storage.writes)},{"bytes_written",qint64(storage.bytesWritten)},
                       {"slots",int(storage.weeks.size())},{"watered_ml",qint64(t.wateredMl())}};
    values["lawn_um"]=qint64(t.lawnUm());
    values["manual_target_um"]=qint64(t.manualTargetUm);
    values["et0_um"]=qint64(t.et0Um);
    values["et0_days"]=int(t.et0Days);
    values["reference_days"]=int(t.referenceDays);
    values["target_modes"]=int(t.modes);
    values["partial"]=t.partial;
    values["debt_um"]=qint64(t.debtUm);
    values["debt_changed"]=bool(t.flags&pumpomat::DebtChanged);
    values["covered"]=bool(t.flags&pumpomat::Covered);
    values["deferred"]=bool(t.flags&pumpomat::Deferred);
    values["completed"]=bool(t.flags&pumpomat::Completed);
    values["interrupted"]=bool(t.flags&pumpomat::Interrupted);
    values["missing_coverage"]=bool(t.flags&pumpomat::MissingCoverage);
    const char* names[]={"manual","scheduled","saved","pump_out","collected","tap_fill","demand"};
    static_assert(sizeof(names)/sizeof(*names)==pumpomat::statCount,"Missing stats field");
    for (unsigned i=0;i<pumpomat::statCount;++i) {
      const auto& amount=t[pumpomat::Stat(i)];
      const QString name=names[i];
      values[name+"_ml"]=qint64(amount.ml);
      values[name+"_um"]=qint64(amount.um);
      values[name+"_estimated"]=amount.estimated;
    }
    return values;
  }
  if (cmd=="nvm") {
    fields(args,{"nvm"});
    NvmImage image{r.savedMeters(),r.savedAlerts(),r.savedStats()};
    if (args.contains("nvm")) {
      const auto name=imageName(args);
      if (images.size()>=32 && !images.contains(name))
        throw RequestError{"invalid_argument","Maximum 32 NVM images per session"};
      images.insert(name,image);
    }
    return image.describe();
  }
  if (cmd=="inject" || cmd=="clear_faults") {
    changeLab(r,args,cmd=="clear_faults");
  } else if (cmd=="clock") {
    fields(args,{"utc","zone"});
    setCalendar(r,args);
  } else if (cmd=="power_cycle") {
    fields(args,{"offUs"});
    r.cyclePower(Time(number(args,"offUs",1,3600000000.0,true)));
  } else if (cmd=="status") fields(args,{});
  else if (cmd=="boot" || cmd=="step") {
    fields(args,{});
    if (r.frozen() || !r.board().logicOk())
      throw RequestError{"not_ready","Restore controller power and resume execution before stepping"};
    if (cmd=="step" || !r.network().ready) r.stepLoop();
  } else if (cmd=="advance") {
    fields(args,{"us"});
    Time remaining=Time(number(args,"us",1,3600000000.0,true));
    while (remaining) {
      const auto chunk=std::min<Time>(remaining,1000000);
      r.advance(chunk);
      remaining-=chunk;
      r.clearEvents(); // Keep memory bounded through large time jumps.
    }
#ifdef SIL_WEATHER_FIXTURE
  } else if (cmd=="forecast_fixture") {
    fields(args,{"port","timeoutMs"});
    const auto port=quint16(number(args,"port",1,65535,true));
    const int timeout=args.contains("timeoutMs") ? int(number(args,"timeoutMs",50,10000,true)) : 2000;
    fixture=std::make_unique<OpenMeteo>(nullptr,port,timeout);
    r.forecast.useLive();
    r.forecast.request();
#endif
  } else if (cmd=="et0") {
    fields(args,{"days","zone","latencyMs"});
    const auto zone=args.contains("zone") ? args.value("zone").toString() :
      QString::fromLatin1(r.network().zoneName());
    if (zone!="UTC" && zone!="Europe/Stockholm")
      throw RequestError{"invalid_argument","ET0 zone must be UTC or Europe/Stockholm"};
    const auto delay=args.contains("latencyMs") ? unsigned(number(args,"latencyMs",0,600000,true)) : 0;
    const auto rows=args.value("days");
    if (!rows.isArray() || rows.toArray().size()>366)
      throw RequestError{"invalid_argument","Expected at most 366 ET0 days"};
    std::vector<VirtualEt0::Sample> timeline;
    for (const auto row:rows.toArray()) {
      const auto pair=row.toArray();
      const auto date=QDate::fromString(pair.at(0).toString(),Qt::ISODate);
      if (pair.size()!=2 || !date.isValid() || date.toString(Qt::ISODate)!=pair.at(0).toString())
        throw RequestError{"invalid_argument","Expected [YYYY-MM-DD, ET0 mm]"};
      const auto day=QDate(1970,1,1).daysTo(date);
      if (day<=0 || (!timeline.empty() && day<=timeline.back().day))
        throw RequestError{"invalid_argument","ET0 dates must be increasing and after 1970-01-01"};
      VirtualEt0::Sample sample;
      sample.day=uint32_t(day);
      sample.depth100=uint16_t(std::round(number({{"mm",pair[1]}},"mm",0,655.35)*100));
      timeline.push_back(sample);
    }
    r.forecast.et0.configure(std::move(timeline),zone.toStdString(),r.savedMeters().weather,delay);
  } else if (cmd=="forecast") {
    fields(args,{"hours","online","fail","latencyMs","refresh"});
    auto& source=r.forecast;
    for (auto key:{"online","fail","refresh"})
      if (args.contains(key) && !args.value(key).isBool())
        throw RequestError{"invalid_argument",QString(key)+" must be boolean"};
    const auto delay=args.contains("latencyMs") ? unsigned(number(args,"latencyMs",0,600000,true)) : source.latencyMs;
    if (args.contains("hours")) {
      const auto now=r.network().utc;
      if (!args.value("hours").isArray() || now<=0)
        throw RequestError{"invalid_argument","Forecast replay requires a clock and hourly rows"};
      std::vector<ForecastHour> timeline;
      int previous=-1;
      for (const auto row:args.value("hours").toArray()) {
        const auto parts=row.toArray();
        if (parts.size()!=4) throw RequestError{"invalid_argument","Expected offset, rain, showers, probability"};
        QJsonObject values{{"offset",parts[0]},{"rain",parts[1]},{"showers",parts[2]},{"pop",parts[3]}};
        const int offset=int(number(values,"offset",previous+1,500,true));
        previous=offset;
        timeline.push_back({(now/3600+1+offset)*3600,
          int(std::round(number(values,"rain",0,999)*1000)),
          int(std::round(number(values,"showers",0,999)*1000)),int(number(values,"pop",0,100,true))});
      }
      source.configure(std::move(timeline));
    }
    source.latencyMs=delay;
    if (args.contains("online")) source.link=args.value("online").toBool() ? VirtualForecast::Link::Online : VirtualForecast::Link::Offline;
    if (args.contains("fail")) source.fail=args.value("fail").toBool();
    if (args.value("refresh").toBool(true)) source.request();
  } else if (cmd=="rain") {
    fields(args,{"lpm"});
    r.setRain(number(args,"lpm",0,100000));
  } else if (cmd=="press") {
    fields(args,{"key"});
    const QString key=args.value("key").toString();
    Input pin;
    if (key=="left") pin=Input::ValveKey;
    else if (key=="middle") pin=Input::RearmKey;
    else if (key=="right") pin=Input::PumpKey;
    else throw RequestError{"invalid_argument","key must be left, middle or right"};
    if (!r.network().ready) throw RequestError{"not_ready","Boot the controller first"};
    r.setInput(pin,false);
    r.advance(30000);
    r.setInput(pin,true);
    r.advance(30000);
  } else if (cmd=="water" || cmd=="stop" || cmd=="control") {
    QByteArray path="/api/stop";
    if (cmd=="water") {
      fields(args,{"litres"});
      const int litres=int(number(args,"litres",1,pumpomat::maxRunLitres,true));
      path="/api/water/"+QByteArray::number(litres);
    } else if (cmd=="control") {
      fields(args,{"action"});
      static const QMap<QString,QByteArray> routes{
        {"enter","/api/test/enter"},{"rearm","/api/rearm"},
        {"valve_on","/api/valve/on"},{"valve_off","/api/valve/off"},
        {"pump_on","/api/pump/on"},{"pump_off","/api/pump/off"}};
      path=routes.value(args.value("action").toString());
      if (path.isEmpty()) throw RequestError{"invalid_argument","Unknown Test action"};
    } else fields(args,{});
    if (r.frozen()) throw RequestError{"not_ready","Resume the frozen controller first"};
    // Exercise the real local request checks. No GPIO shortcuts.
    const int code=r.network().post(path.constData(),true);
    if (code==503) throw RequestError{"not_ready","Boot the controller first"};
    if (code!=202) throw RequestError{"rejected",QString("Firmware rejected command (%1)").arg(code)};
    // A caller can advance into a HAL delay in the middle of an iteration.
    // Finish that iteration and, if necessary, the one that consumes the request.
    r.stepLoop();
    if (r.network().pending!=pumpomat::Command::None) r.stepLoop();
  } else throw RequestError{"unknown_command","Unknown command: "+cmd};
  r.clearEvents();
  return snapshot();
}

QJsonObject Session::execute(const QJsonObject& request) {
  QJsonObject reply{{"version",version},{"ok",false}};
  try {
    if (request.contains("id")) {
      const auto id=request.value("id");
      if (!id.isString()) number(request,"id",0,9007199254740991.0,true);
      reply["id"]=id;
    }
    fields(request,{"version","id","cmd","args"});
    if (request.contains("version") && request.value("version").toInt(-1)!=version)
      throw RequestError{"unsupported_version","Expected protocol version 1"};
    if (!request.value("cmd").isString() || request.value("cmd").toString().isEmpty() ||
        (request.contains("args") && !request.value("args").isObject()))
      throw RequestError{"invalid_request","Expected a command string and optional args object"};
    reply["result"]=dispatch(request.value("cmd").toString(),request.value("args").toObject());
#ifdef SIL_WEATHER_FIXTURE
    if (fixture) fixture->poll(*runtime);
#endif
    reply["ok"]=true;
  } catch (const RequestError& error) {
    reply["error"]=QJsonObject{{"code",error.code},{"message",error.message}};
  } catch (const std::invalid_argument& error) {
    reply["error"]=QJsonObject{{"code","invalid_argument"},{"message",QString::fromUtf8(error.what())}};
  } catch (const std::exception& error) {
    reply["error"]=QJsonObject{{"code","runtime_error"},{"message",QString::fromUtf8(error.what())}};
  }
  reply["timeUs"]=qint64(runtime->now());
  return reply;
}
}
