#pragma once

#include "ocr_page.h"

namespace Zalos::Core::Ocr {

QString toTsv(const Table& table);
QString toHtml(const Table& table);

}
