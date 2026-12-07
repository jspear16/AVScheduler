#pragma once

#include "ScheduleGenerator.h"

#include <QImage>

// Renders a schedule as a simple two-column table (date | volunteers), ready to save as PNG.
QImage renderScheduleImage(const Schedule &schedule, const QString &title);
