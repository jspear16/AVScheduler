#pragma once

#include <QDate>
#include <QHash>
#include <QStringList>
#include <QVector>

const int PeoplePerShift = 2;

struct Shift
{
    QDate date;
    QStringList people;

    bool isShortStaffed() const { return people.size() < PeoplePerShift; }
};

using Schedule = QVector<Shift>;

// One date that needs covering, plus everyone who said they can make it.
struct ShiftSlot
{
    QDate date;
    QStringList available;
};

struct GeneratorResult
{
    QVector<Schedule> schedules;     // best (most balanced) first
    double possibleCombinations = 0; // ignores the per-person limit, can be huge
    bool searchWasCapped = false;    // true if we stopped before trying everything
};

// Builds every valid schedule (up to resultLimit) for the given dates.
// Each shift gets PeoplePerShift people when enough are available; otherwise everyone
// available is used and the shift is short-staffed. maxShiftsPerPerson = 0 means no limit.
GeneratorResult generateSchedules(const QVector<ShiftSlot> &shiftSlots, int maxShiftsPerPerson, int resultLimit);

int countShortStaffedShifts(const Schedule &schedule);
QHash<QString, int> countShiftsPerPerson(const Schedule &schedule);
