#pragma once

#include "editor/SimaiTextEditPolicy.h"

namespace miacode::editor {

// Captions and filenames are authored content. Simai punctuation conversion
// and paired-bracket deletion must leave them alone.
bool inAlphaLiteral(const QString& text, int position);
bool completeAlphaParameter(const QString& text, const QString& input, int key, SimaiTextEditTransaction& edit);

}  // namespace miacode::editor
