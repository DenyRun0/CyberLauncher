#pragma once
#include "mainwindow.h"

namespace bundles {
void writePack(const Target& source,const QString& name,const QString& output,core::Status& status);
std::string readPack(const QString& file,const std::set<std::string>& supported,core::Status& status);
}
