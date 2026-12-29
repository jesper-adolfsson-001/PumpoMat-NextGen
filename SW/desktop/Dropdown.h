#pragma once
#include <QComboBox>
#include <QListView>

// A native Windows combo popup can keep the OS menu background even when
// the field uses the simulator palette. Use a styled list for every popup.
inline QComboBox* makeDropdown(const char* name) {
  auto box=new QComboBox;
  box->setObjectName(name);
  box->setView(new QListView(box));
  return box;
}
