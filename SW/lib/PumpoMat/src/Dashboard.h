#pragma once
#include "Stats.h"
#include "WifiUi.h"
#include "CalibrationRun.h"
#include "Watering.h"
#include "Weekly.h"
#include <array>

namespace pumpomat {
struct Network;
enum class Page { Home, Test, Meters, Volume, Alerts, Calibration, Dose, Review, Job, Wizard, RainEdit, ClearRain, Weekly, Days, WeekValue, ConfirmTimed, FactoryReset, Stats, TestHome, Wifi, ClearStats, StatsCleared, NextWatering, Weather, Web, Zone, Update, Firmware, Unsaved };
namespace SetupRow {
enum : unsigned {
  Alerts, Weekly, NextWatering, ClearRain, Wizard, Wifi, Weather, Test, Web, Zone, Firmware,
  Brightness, Timeout,
  Retention, Memory, Cap,
  CollectArea, WaterArea, Minimum,
  Usable, Limit, Delay, Rain, RainLimit,
  Inlet, Outlet, InletPpl, OutletPpl, Fill, Drain,
  Factor, MaxFill, MaxDrain,
  OffFlow,
  Save, ClearStats, FactoryReset,
  WateringMenu, RainMenu, TankMenu, Connections, DisplayMenu, SystemMenu, ProtectionMenu, Count,
  Root=Count
};
inline bool timing(unsigned row) { return row==Fill || row==Drain; }
struct Menu {
  const char* title;
  unsigned count;
  unsigned rows[10];
  unsigned index(unsigned row) const {
    for (unsigned i=0;i<count;++i) if (rows[i]==row) return i;
    return 0;
  }
  unsigned next(unsigned row) const { return rows[(index(row)+1)%count]; }
};
inline const Menu& menu(unsigned group) {
  static constexpr Menu menus[]={
    {"WATERING",7,{Weekly,NextWatering,WaterArea,Minimum,Limit,Weather,Save}},
    {"RAIN MANAGEMENT",8,{Retention,Memory,Cap,CollectArea,Rain,RainLimit,ClearRain,Save}},
    {"TANK & METERS",10,{Usable,Wizard,Inlet,Outlet,InletPpl,OutletPpl,Fill,Drain,ProtectionMenu,Save}},
    {"CONNECTIVITY",3,{Wifi,Web,Firmware}},
    {"DISPLAY & TIME",4,{Brightness,Timeout,Zone,Save}},
    {"SYSTEM",3,{Test,ClearStats,FactoryReset}},
    {"PROTECTION",6,{Delay,Factor,MaxFill,MaxDrain,OffFlow,Save}},
    {"SETUP",7,{Alerts,WateringMenu,RainMenu,TankMenu,Connections,DisplayMenu,SystemMenu}}
  };
  static_assert(sizeof(menus)/sizeof(*menus)==Root-WateringMenu+1,"Incomplete Setup menu");
  return menus[group-WateringMenu];
}
}
namespace WeekRow {
enum : unsigned { Enable, Units, Target, Days, Time, Rain, Mode, Factor, Maximum, Save, Count };
}
namespace WeatherRow {
enum : unsigned { Enable, Location, Hours, Pop, Forget, Save, Refresh, Count };
}
struct WeatherEditor {
  unsigned row=0,cursor=0;
  bool editing=false,invalid=false,legacyUtc=false;
  const char* zoneName(const WeatherSettings& w) const {
    return w.zone[0] ? w.zone : legacyUtc ? "UTC" : "Europe/Stockholm";
  }
  uint16_t zonePage=0,zoneCursor=0;
  void openZone(const WeatherSettings&);
  void chooseZone(WeatherSettings&,bool left,bool middle,bool right);
  char coordinates[2][12]={};
  void open(const WeatherSettings&);
  void edit(WeatherSettings&,bool left,bool middle,bool right);
};
struct Navigation {
  const char* updateVersion=nullptr;
  bool updating=false,approvalDraft=true;
  Page page=Page::Home, confirmFrom=Page::Meters, promptFrom=Page::Meters;
  unsigned group=SetupRow::Root;
  void enterGroup(unsigned id) {
    if (id==SetupRow::ProtectionMenu) beforeProtection=draft;
    group=id;
    row=SetupRow::menu(group).rows[0];
    saveFailed=false;
  }
  void up() {
    row=group;
    group=group==SetupRow::ProtectionMenu ? SetupRow::TankMenu : SetupRow::Root;
    saveFailed=false;
  }
  bool testing() const { return page==Page::Test || page==Page::TestHome; }
  WifiScreen wifiScreen=WifiScreen::Status;
  unsigned wifiRow=0;
  WeatherEditor weather;
  MeterSettings draft;
  MeterSettings beforeProtection;
  CalibrationRun run;
  unsigned row=0, dose=MeterRecord::defaultDose, weekRow=0, day=0;
  bool weeklyPage() const { return page==Page::Weekly || page==Page::Days || page==Page::WeekValue || page==Page::ConfirmTimed; }
  bool editWeek(unsigned edges,unsigned step);
  bool saveFailed=false;
};

class Dashboard {
 public:
  explicit Dashboard(Display& display) : d(display) {}
  StatsView stats;
  WifiUi* wifi=nullptr;
  ForecastUi* provider=nullptr;
  void invalidate() { initialized=false; }
  void render(const Navigation&,const Controls&,const Watering&,unsigned pressed,bool led,
              uint32_t now,const Schedule&,const RainForecast&,const Network*);
 private:
  Display& d;
  // Compare small display fields, without padding bytes or redraws for every pulse.
  using View = std::array<int,69>;
  View previous{};
  uint32_t lastRefresh=0,lastHome=0;
  bool initialized=false;
  uint64_t in=0,out=0, inMl=0,outMl=0;
  bool lit=false;
  static void formatRain(char* line,unsigned size,const Controls&);
  void statusLamp(Severity severity,bool led,bool full);
  void scheduleLine(char* line,int y,uint16_t color);
  void home(const Controls&,const Watering&,bool testing,unsigned pressed,const Schedule&,const DosePreview&,uint32_t now,bool full);
  int wifiStrength() const;
  void wifiRing(int y);
  void webPanel(const Navigation&,unsigned pressed);
  void wifiPanel(const Navigation&,unsigned pressed);
  void weatherPanel(const Navigation&,unsigned pressed);
  void forecastPanel(const RainForecast&,const ForecastPolicy&,const Network*,unsigned pressed);
  void statsPanel(const StatsView&,unsigned pressed,bool clockValid);
  void nextWatering(const Controls&,const Schedule&,const DosePreview&,bool draft,unsigned pressed);
  void weeklyPanel(const Navigation&,const Schedule&,unsigned pressed);
  void delivery(const Watering&,const MeterSettings&);
  void wizard(const Navigation&,const Controls&,unsigned pressed);
  void watering(const Navigation&,const Controls&,const Watering&,unsigned pressed);
  void text(int x,int y,const char* value,uint16_t color,uint16_t background=0);
  void keys(const char*,const char*,const char*,unsigned pressed);
};
}
