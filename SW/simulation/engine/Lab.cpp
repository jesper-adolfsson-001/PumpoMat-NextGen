#include "Lab.h"
#include "Preconditions.h"
#include <QJsonArray>
#include <QStringList>

namespace sil {
namespace {
void checkEmpty(const QJsonObject& obj) {
  if (!obj.isEmpty()) throw RequestError{"invalid_argument","Unexpected field: "+obj.begin().key()};
}

QJsonObject section(const QJsonObject& args,QString key) {
  if (args.contains(key) && !args.value(key).isObject())
    throw RequestError{"invalid_argument",key+" requires an object"};
  return args.value(key).toObject();
}

double take(QJsonObject& obj,QString key,double lo,double hi,double fallback,bool integer=false) {
  if (!obj.contains(key)) return fallback;
  const auto v=obj.take(key);
  const double n=v.toDouble(-1);
  if (n<lo || n>hi || (integer && n!=double(qint64(n))))
    throw RequestError{"invalid_argument",QString("%1 requires %2 in [%3, %4]").arg(key,
      integer ? "an integer" : "a number").arg(lo).arg(hi)};
  return n;
}

const QStringList positions{"normal","open","closed"};
int position(QJsonObject& args,QString key) {
  if (!args.contains(key)) return -1;
  int index=int(positions.indexOf(args.take(key).toString()));
  if (index<0) throw RequestError{"invalid_argument",key+" requires normal, open or closed"};
  return index;
}

int flag(QJsonObject& args,QString key) {
  if (!args.contains(key)) return -1;
  const auto v=args.take(key);
  if (!v.isBool()) throw RequestError{"invalid_argument",key+" requires a boolean"};
  return v.toBool();
}

QJsonObject circuit(const Circuit& c) {
  return {{"command",c.command},{"armed",c.armed},{"coil",c.coil},{"engaged",c.engaged},
          {"contact",c.contact},{"sensed",c.sensed},{"driver",c.driver},{"rearm",c.rearm}};
}
}

WaterConfig tankConfig(const QJsonObject& args) {
  auto obj=section(args,"physics");
  WaterConfig t;
  t.capacity=take(obj,"capacity_l",0,100000,t.capacity);
  t.low=take(obj,"low_l",0,100000,t.low);
  t.high=take(obj,"high_l",0,100000,t.high);
  t.hysteresis=take(obj,"hysteresis_l",0,100000,t.hysteresis);
  t.inlet=take(obj,"inlet_lpm",0,100000,t.inlet);
  t.pump=take(obj,"pump_lpm",0,100000,t.pump);
  t.leak=take(obj,"leak_lpm",0,100000,t.leak);
  t.inletPulses=int(take(obj,"inlet_ppl",1,1000000,t.inletPulses,true));
  t.outletPulses=int(take(obj,"outlet_ppl",1,1000000,t.outletPulses,true));
  t.startupMs=int(take(obj,"startup_ms",0,3600000,t.startupMs,true));
  t.floatDelayMs=int(take(obj,"float_delay_ms",0,3600000,t.floatDelayMs,true));
  checkEmpty(obj);
  return t;
}

Thresholds powerConfig(const QJsonObject& args) {
  auto obj=section(args,"thresholds");
  Thresholds t;
  auto band=[&](QString name,Band& value) {
    if (!obj.contains(name)) return;
    const auto pair=obj.take(name).toArray();
    if (pair.size()!=2) throw RequestError{"invalid_argument",name+" requires [minimum, restart] in mV"};
    value={pair.at(0).toInt(),pair.at(1).toInt()};
  };
  band("converter",t.converter);
  band("monitor",t.monitor);
  band("floats",t.floats);
  band("meters",t.meters);
  band("relay",t.relay);
  band("valve",t.valve);
  checkEmpty(obj);
  t.validate();
  return t;
}

void changeLab(Runtime& r,QJsonObject a,bool clear) {
  const auto when=Time(take(a,"atUs",double(r.now()),9007199254740991.,double(r.now()),true));
  if (clear) checkEmpty(a);
  else if (a.isEmpty()) throw RequestError{"invalid_argument","Specify at least one change"};

  // Validate the entire change now. Unspecified values must be read when the
  // event fires, so overlapping patches don't undo earlier scheduled changes.
  const int low=position(a,"low_float"), high=position(a,"high_float");
  const int pump=position(a,"pump_relay"), valve=position(a,"valve");
  const int inPct=int(take(a,"inlet_percent",0,200,-1,true));
  const int outPct=int(take(a,"outlet_percent",0,200,-1,true));
  const double in=take(a,"inlet_lpm",0,100000,-1), out=take(a,"pump_lpm",0,100000,-1);
  const double leak=take(a,"leak_lpm",0,100000,-1), rain=take(a,"rain_lpm",0,100000,-1);
  const int mv=int(take(a,"voltage_mv",0,30000,-1,true));
  const Time ramp=Time(take(a,"ramp_us",1,3600000000.,0,true));
  const Time dip=Time(take(a,"dip_us",1,3600000000.,0,true));
  if ((ramp && dip) || ((ramp || dip) && mv<0))
    throw RequestError{"invalid_argument","Use voltage_mv with either ramp_us or dip_us"};
  const int field=flag(a,"field_connected"), usb=flag(a,"usb"), logic=flag(a,"logic_enabled");
  const int writeFailure=flag(a,"settings_write_failure");
  const int frozen=flag(a,"frozen"), left=flag(a,"left"), middle=flag(a,"middle"), right=flag(a,"right");
  const auto inEdges=uint32_t(take(a,"inlet_pulses",1,UINT32_MAX,0,true));
  const auto outEdges=uint32_t(take(a,"outlet_pulses",1,UINT32_MAX,0,true));
  checkEmpty(a);
  auto apply=[=](Runtime& sim) {
    const auto& tank=*sim.water();
    const auto& cfg=tank.config();
    if (clear) {
      sim.failSettingsWrites=false;
      sim.setFaults({});
      sim.setRates(cfg.inlet,cfg.pump,cfg.leak);
      sim.setVoltage(Supply{}.inputMv);
      sim.setUsb(false);
      sim.setLogic(true);
      sim.setInput(Input::FieldOk,true);
      sim.freeze(false);
      for (auto key:{Input::ValveKey,Input::RearmKey,Input::PumpKey}) sim.setInput(key,true);
      return;
    }
    if (usb==1) sim.setUsb(true);
    if (ramp) sim.rampTo(mv,ramp);
    else if (dip) sim.dipTo(mv,dip);
    else if (mv>=0) sim.setVoltage(mv);
    if (usb==0) sim.setUsb(false);
    if (logic>=0) sim.setLogic(logic!=0);
    if (field>=0) sim.setInput(Input::FieldOk,field!=0);
    if (writeFailure>=0) sim.failSettingsWrites=writeFailure!=0;
    if (frozen>=0) sim.freeze(frozen!=0);
    if (left>=0) sim.setInput(Input::ValveKey,!left);
    if (middle>=0) sim.setInput(Input::RearmKey,!middle);
    if (right>=0) sim.setInput(Input::PumpKey,!right);
    auto f=sim.board().faults();
    if (low>=0) f.floats[0]=FloatFault(low);
    if (high>=0) f.floats[1]=FloatFault(high);
    if (pump>=0) f.actuators[0]=ActuatorFault(pump);
    if (valve>=0) f.actuators[1]=ActuatorFault(valve);
    if (inPct>=0) f.percent[0]=inPct;
    if (outPct>=0) f.percent[1]=outPct;
    sim.setFaults(f);
    if (rain>=0) sim.setRain(rain);
    if (in>=0 || out>=0 || leak>=0)
      sim.setRates(in<0 ? tank.inletRate() : in,out<0 ? tank.pumpRate() : out,leak<0 ? tank.leakRate() : leak);
    if (inEdges) sim.injectPulses(Meter::Inlet,inEdges);
    if (outEdges) sim.injectPulses(Meter::Outlet,outEdges);
  };
  if (when==r.now()) apply(r);
  else r.at(when,apply);
}

QJsonObject hardwareState(const Runtime& r) {
  const auto& b=r.board();
  const auto& s=b.supply();
  const auto& f=b.faults();
  auto pressed=[&](Input key) { return b.logicOk() && !r.input(key); };
  return {{"pump",circuit(b.circuit(Channel::Pump))},{"valve",circuit(b.circuit(Channel::Valve))},
          {"fieldOk",b.fieldOk()},{"millivolts",s.inputMv},{"fieldConnected",s.fieldConnected},
          {"settingsWriteFailure",r.failSettingsWrites},{"logicOk",b.logicOk()},{"logicEnabled",s.logicEnabled},{"frozen",r.frozen()},
          {"usb",s.usb},{"converter",s.converter},{"railMv",s.railMv()},
          {"floatsPowered",s.floats},{"metersPowered",s.meters},
          {"left",pressed(Input::ValveKey)},{"middle",pressed(Input::RearmKey)},{"right",pressed(Input::PumpKey)},
          {"led",r.output(Output::Led)},{"backlightHighTicks",int(r.backlight().highTicks)},
          {"inletCounter",r.count(Meter::Inlet)},{"outletCounter",r.count(Meter::Outlet)},
          {"lowFloat",positions.at(int(f.floats[0]))},{"highFloat",positions.at(int(f.floats[1]))},
          {"pumpRelay",positions.at(int(f.actuators[0]))},{"valveFault",positions.at(int(f.actuators[1]))},
          {"inletPercent",int(f.percent[0])},{"outletPercent",int(f.percent[1])}};
}
}
