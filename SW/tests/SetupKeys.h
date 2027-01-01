#pragma once
#include "Dashboard.h"
#include <cstdlib>

// Exercise the real panel keys. Never set the application cursor directly.
namespace paneltest {
inline unsigned groupOf(unsigned row) {
  using namespace pumpomat::SetupRow;
  for (unsigned g=WateringMenu;g<=Root;++g) {
    const auto& m=menu(g);
    if (m.rows[m.index(row)]==row) return g;
  }
  std::abort();
}
inline unsigned moves(unsigned from,unsigned to) {
  const auto& m=pumpomat::SetupRow::menu(groupOf(from));
  if (m.rows[m.index(to)]!=to) std::abort();
  return (m.index(to)+m.count-m.index(from))%m.count;
}
template<class Next,class Open>
void highlight(unsigned row,Next next,Open open,bool home=true) {
  using namespace pumpomat::SetupRow;
  if (home) next();
  const auto group=groupOf(row);
  const auto parent=group==ProtectionMenu ? TankMenu : group;
  if (parent!=Root) {
    for (unsigned i=0;i<menu(Root).index(parent);++i) next();
    open();
    if (parent!=group) {
      for (unsigned i=0;i<menu(parent).index(group);++i) next();
      open();
    }
  }
  for (unsigned i=0;i<menu(group).index(row);++i) next();
}
}
