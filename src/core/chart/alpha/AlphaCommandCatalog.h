#pragma once

#include "core/chart/alpha/AlphaSyntax.h"

#include <optional>

namespace miacode::alpha {

std::optional<Kind> commandKind(QStringView name);

}  // namespace miacode::alpha
