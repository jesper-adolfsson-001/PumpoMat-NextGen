#include "Dashboard.h"
#include <stdio.h>
#include <string.h>

namespace pumpomat {
namespace {
constexpr uint16_t white=0xffff,cyan=0x07ff,amber=0xfd60,muted=0xa617,teal=0x032e;

// Both axes use a sign, three degrees digits and six fractional digits.
int32_t degrees(const char* line) {
  int32_t value=0;
  for (unsigned i=1;i<=10;++i) if (i!=4) value=value*10+(line[i]-'0');
  return line[0]=='-' ? -value : value;
}
}

void WeatherEditor::open(const WeatherSettings& w) {
  for (unsigned i=0;i<2;++i) {
    const int32_t value=w.located() ? (i ? w.longitude : w.latitude) : 0;
    const unsigned magnitude=unsigned(value<0 ? -value : value);
    snprintf(coordinates[i],sizeof(coordinates[i]),"%c%03u.%06u",
             value<0 ? '-' : '+',magnitude/1000000,magnitude%1000000);
  }
  cursor=0;
  editing=true;
  invalid=false;
}

void WeatherEditor::edit(WeatherSettings& w,bool left,bool middle,bool right) {
  if (left) { editing=false; return; }
  if (middle) {
    if (cursor<21) {
      ++cursor;
      if (cursor%11==4) ++cursor;
      return;
    }
    const auto lat=degrees(coordinates[0]),lon=degrees(coordinates[1]);
    const bool badLat=lat < -90000000 || lat>90000000;
    if (badLat || lon < -180000000 || lon>180000000) {
      invalid=true;
      cursor=badLat ? 1 : 12;
      return;
    }
    const bool moved=w.latitude!=lat || w.longitude!=lon;
    w.latitude=lat;
    w.longitude=lon;
    if (moved && w.automatic()) w.locate();
    editing=false;
  } else if (right) {
    invalid=false;
    char& digit=coordinates[cursor/11][cursor%11];
    if (cursor%11==0) digit=digit=='+' ? '-' : '+';
    else digit=digit=='9' ? '0' : char(digit+1);
  }
}

namespace {
// Keep every IANA name for saved records and forecasts. Only the manual
// picker restricts which regions can be offered as new choices.
bool region(const char* name) {
  static const char* const regions[]={"Africa/","America/","Antarctica/","Arctic/","Asia/",
                                      "Atlantic/","Australia/","Europe/","Indian/","Pacific/"};
  for (auto prefix:regions) if (!strncmp(name,prefix,strlen(prefix))) return true;
  return false;
}

bool sameGroup(unsigned a,unsigned b,unsigned level) {
  const char* x=LocalZone::name(a);
  const char* y=LocalZone::name(b);
  if (!x || !y) return false;
  const char* sep=strchr(x,'/');
  return sep && !strncmp(x,y,size_t(sep-x)+level);
}

}

void WeatherEditor::openZone(const WeatherSettings& w) {
  zonePage=1;
  zoneCursor=LocalZone::find(zoneName(w));
}

void WeatherEditor::chooseZone(WeatherSettings& w,bool left,bool middle,bool right) {
  if (left) { zonePage=0; return; }
  if (middle) {
    unsigned next=zoneCursor+1;
    if (zonePage==1) {
      // The sorted database interleaves legacy aliases with region names.
      while (sameGroup(zoneCursor,next,1)) ++next;
      for (;;++next) {
        const char* name=LocalZone::name(next);
        if (!name) { next=1; name=LocalZone::name(next); }
        if (region(name) || !strcmp(name,"UTC")) break;
      }
    } else {
      while (zonePage==2 && sameGroup(zoneCursor,next,2)) ++next;
      if (!sameGroup(zoneCursor,next,zonePage-1)) {
        next=zoneCursor;
        while (next>1 && sameGroup(zoneCursor,next-1,zonePage-1)) --next;
      }
    }
    // Returning to the current region or initial restores the selected city.
    const unsigned saved=LocalZone::find(zoneName(w));
    zoneCursor=zonePage<3 && sameGroup(next,saved,zonePage) ? saved : next;
  } else if (right) {
    const char* name=LocalZone::name(zoneCursor);
    if (zonePage<3 && region(name)) { ++zonePage; return; }
    if (strcmp(name,"UTC")==0 || zonePage==3) {
      w.zoneMode=w.Manual;
      strcpy(w.zone,name);
    }
    zonePage=0;
  }
}

void Dashboard::weatherPanel(const Navigation& nav,unsigned pressed) {
  const auto& editor=nav.weather;
  const auto& w=nav.draft.weather;
  if (editor.zonePage) {
    const char* name=LocalZone::name(editor.zoneCursor);
    const char* slash=strchr(name,'/');
    char label[42];
    if (editor.zonePage==1 && region(name)) {
      text(6,22,"Region",cyan);
      snprintf(label,sizeof(label),"%.*s",int(slash-name),name);
    } else if (editor.zonePage==2) {
      text(6,22,"City initial",cyan);
      snprintf(label,sizeof(label),"Starts with %c",slash[1]);
    } else {
      text(6,22,editor.zonePage==1 && strcmp(name,"UTC") ? "Keep current" : "Time zone",cyan);
      snprintf(label,sizeof(label),"%s",name);
    }
    char first[23];
    snprintf(first,sizeof(first),"%.22s",label);
    text(6,48,first,white);
    if (strlen(label)>22) text(6,62,label+22,white);
    keys("Back","Next","Select",pressed);
    return;
  }
  if (nav.page==Page::Zone) {
    const bool location=w.automatic(), available=w.enabled && w.located();
    const char* zone=editor.zoneName(w);
    const int y=editor.row==0 ? 20 : editor.row==1 ? 39 : 71;
    d.fillRect(2,y,156,editor.row==1 ? 26 : 13,teal);
    text(6,23,"Mode",white,editor.row==0 ? teal : 0);
    text(96,23,location ? "Location" : "Manual",cyan,editor.row==0 ? teal : 0);
    char first[24];
    snprintf(first,sizeof(first),"%.23s",zone);
    text(6,42,first,white,editor.row==1 ? teal : 0);
    if (strlen(zone)>23) text(6,54,zone+23,white,editor.row==1 ? teal : 0);
    text(6,74,"Save settings",white,editor.row==2 ? teal : 0);
    if (nav.saveFailed) text(6,94,"Save failed",amber);
    else if (!available) {
      text(6,88,"Location needs",muted);
      text(6,99,"Open-Meteo on + coords",muted);
    } else text(6,94,w.zoneMode==w.Pending ? "Awaiting forecast" :
                location ? "From Open-Meteo" : "Manual time zone",muted);
    keys("Back","Next",editor.row==2 ? "Save" : editor.row==1 ? "Edit" : available ? "Change" : "",pressed);
    return;
  }
  if (editor.editing) {
    text(6,24,"Location in degrees",white);
    for (unsigned i=0;i<2;++i) {
      const int y=41+20*i;
      const bool active=editor.cursor/11==i;
      text(6,y,i ? "Longitude" : "Latitude",active ? white : muted);
      text(85,y,editor.coordinates[i],active ? cyan : muted);
      if (active) d.drawFastHLine(85+6*(editor.cursor%11),y+9,5,amber);
    }
    text(6,82,editor.invalid ? "Outside range" : "Lat +/-90   Lon +/-180",editor.invalid ? amber : muted);
    text(6,99,"Live sends location",amber);
    keys("Cancel",editor.cursor==21 ? "Done" : "Next",editor.cursor%11 ? "+1" : "Sign",pressed);
    return;
  }
  const char* names[]={"Use forecast","Location","Lookahead","Min PoP","Forget location","Save watering","Refresh now"};
  static_assert(sizeof(names)/sizeof(*names)==WeatherRow::Count,"Missing weather row");
  for (unsigned i=0;i<(provider ? WeatherRow::Count : WeatherRow::Refresh);++i) {
    const int y=17+i*10;
    const uint16_t bg=i==editor.row ? teal : 0;
    d.fillRect(2,y,156,10,bg);
    text(6,y+3,names[i],i==WeatherRow::Forget ? amber : white,bg);
    char value[12]={};
    if (i==WeatherRow::Enable) strcpy(value,w.enabled ? "ON" : "OFF");
    if (i==WeatherRow::Location) strcpy(value,w.located() ? "Set" : "Unset");
    if (i==WeatherRow::Hours) snprintf(value,sizeof(value),"%u h",unsigned(w.hours));
    if (i==WeatherRow::Pop) snprintf(value,sizeof(value),"%u%%",unsigned(w.minimumPop));
    if (*value) text(154-6*int(strlen(value)),y+3,value,cyan,bg);
  }
  char status[32]="Live data unavailable";
  if (provider) {
    const auto minute=unsigned(provider->updated/60%1440);
    if (provider->updated) snprintf(status,sizeof(status),"%s %02u:%02u UTC",provider->state,minute/60,minute%60);
    else snprintf(status,sizeof(status),"%s",provider->state);
  }
  const char* hint=nav.saveFailed ? "Save failed. Try again" : !w.valid() ? "Set location first" :
      !w.enabled ? "ET0 mode: Manual" :
      editor.row==WeatherRow::Forget ? "Clears on save" :
      editor.row==WeatherRow::Location ? "Live sends location" : status;
  text(6,101,hint,nav.saveFailed || !w.valid() ? amber : muted);
  const char* actions[]={"Change","Edit","+6 h","+5%","Clear","Save","Refresh"};
  keys("Back","Next",actions[editor.row],pressed);
}
}
