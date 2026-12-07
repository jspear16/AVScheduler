#include "ScheduleGenerator.h"

#include <algorithm>

// Safety valve so a huge team/month can't freeze the UI.
static const long long MaxSearchSteps = 2000000;

static void addCombinations(const QStringList &pool, int start, int crewSize, QStringList &crew,
                            QVector<QStringList> &out)
{
    if (crew.size() == crewSize) {
        out.append(crew);
        return;
    }
    for (int i = start; i < pool.size(); ++i) {
        crew.append(pool[i]);
        addCombinations(pool, i + 1, crewSize, crew, out);
        crew.removeLast();
    }
}

static double binomial(int n, int k)
{
    double result = 1;
    for (int i = 1; i <= k; ++i)
        result = result * (n - k + i) / i;
    return result;
}

// Depth-first search over the dates. At each date it tries the least-used people first,
// so the earliest schedules found are already well balanced.
class ScheduleSearch
{
public:
    ScheduleSearch(const QVector<ShiftSlot> &shiftSlots, int maxShiftsPerPerson, int resultLimit)
        : m_slots(shiftSlots), m_maxShiftsPerPerson(maxShiftsPerPerson), m_resultLimit(resultLimit)
    {
    }

    void run() { visit(0); }

    QVector<Schedule> results;
    bool stoppedEarly = false;

private:
    void visit(int slotIndex)
    {
        if (++m_steps > MaxSearchSteps || results.size() >= m_resultLimit) {
            stoppedEarly = true;
            return;
        }
        if (slotIndex == m_slots.size()) {
            results.append(m_current);
            return;
        }

        const ShiftSlot &slot = m_slots[slotIndex];
        const QVector<QStringList> crews = crewOptionsFor(slot);
        for (const QStringList &crew : crews) {
            for (const QString &name : crew)
                m_shiftCounts[name]++;
            m_current.append(Shift{slot.date, crew});

            visit(slotIndex + 1);

            m_current.removeLast();
            for (const QString &name : crew)
                m_shiftCounts[name]--;
            if (stoppedEarly)
                return;
        }
    }

    QVector<QStringList> crewOptionsFor(const ShiftSlot &slot) const
    {
        QStringList eligible;
        for (const QString &name : slot.available) {
            if (m_maxShiftsPerPerson == 0 || m_shiftCounts.value(name) < m_maxShiftsPerPerson)
                eligible.append(name);
        }

        // Not enough people: everyone eligible works it (short-staffed).
        if (eligible.size() <= PeoplePerShift)
            return {eligible};

        QVector<QStringList> crews;
        QStringList crew;
        addCombinations(eligible, 0, PeoplePerShift, crew, crews);
        std::stable_sort(crews.begin(), crews.end(), [this](const QStringList &a, const QStringList &b) {
            return shiftsAlreadyWorked(a) < shiftsAlreadyWorked(b);
        });
        return crews;
    }

    int shiftsAlreadyWorked(const QStringList &crew) const
    {
        int total = 0;
        for (const QString &name : crew)
            total += m_shiftCounts.value(name);
        return total;
    }

    const QVector<ShiftSlot> &m_slots;
    const int m_maxShiftsPerPerson;
    const int m_resultLimit;
    long long m_steps = 0;
    QHash<QString, int> m_shiftCounts;
    Schedule m_current;
};

// Lower is better: fewest short-staffed shifts first, then the most even spread of shifts.
static QPair<int, int> scoreSchedule(const Schedule &schedule)
{
    int sumOfSquares = 0;
    const QHash<QString, int> counts = countShiftsPerPerson(schedule);
    for (int count : counts)
        sumOfSquares += count * count;
    return qMakePair(countShortStaffedShifts(schedule), sumOfSquares);
}

GeneratorResult generateSchedules(const QVector<ShiftSlot> &shiftSlots, int maxShiftsPerPerson, int resultLimit)
{
    GeneratorResult result;

    result.possibleCombinations = 1;
    for (const ShiftSlot &slot : shiftSlots)
        result.possibleCombinations *= binomial(slot.available.size(), qMin<int>(slot.available.size(), PeoplePerShift));

    ScheduleSearch search(shiftSlots, maxShiftsPerPerson, resultLimit);
    search.run();
    result.searchWasCapped = search.stoppedEarly;

    QVector<QPair<QPair<int, int>, int>> scored; // (score, index into search.results)
    for (int i = 0; i < search.results.size(); ++i)
        scored.append(qMakePair(scoreSchedule(search.results[i]), i));
    std::stable_sort(scored.begin(), scored.end());

    for (const auto &entry : scored)
        result.schedules.append(search.results[entry.second]);
    return result;
}

int countShortStaffedShifts(const Schedule &schedule)
{
    int count = 0;
    for (const Shift &shift : schedule) {
        if (shift.isShortStaffed())
            ++count;
    }
    return count;
}

QHash<QString, int> countShiftsPerPerson(const Schedule &schedule)
{
    QHash<QString, int> counts;
    for (const Shift &shift : schedule) {
        for (const QString &name : shift.people)
            counts[name]++;
    }
    return counts;
}
