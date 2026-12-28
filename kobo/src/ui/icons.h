// The line icons of his apps (tools/icons.py writes them from ~/projects/estilo).
#pragma once
#include <QPainterPath>
namespace ui {
struct Icon { QPainterPath path; bool solid; };
const Icon *icon(const char *name);  // 0 if there is none by that name
}
