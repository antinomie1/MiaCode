#pragma once

#include "editor/SimaiTextEditPolicy.h"

namespace miacode::editor {

bool completeAlphaParameter(const QString& text, const QString& input, int key, SimaiTextEditTransaction& edit);

}  // namespace miacode::editor
