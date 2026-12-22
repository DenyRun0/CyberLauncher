#pragma once
#include <QString>
#include <functional>
class QWidget;

void openSkinCatalog(QWidget* parent, std::function<void(QString)> saved);
