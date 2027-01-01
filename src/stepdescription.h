#pragma once
#include "model.h"

namespace ap {
struct StepDescription {
    QString output;
    QString detail;
};

StepDescription describeStep(const Step& step);
} // namespace ap
