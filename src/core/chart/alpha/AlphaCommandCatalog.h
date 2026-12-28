#pragma once

#include "core/chart/alpha/AlphaSyntax.h"

#include <optional>

namespace miacode::alpha {

std::optional<Kind> commandKind(QStringView name);
const QStringList& easingNames();

}  // namespace miacode::alpha
