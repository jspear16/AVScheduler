#include "MainWindow.h"

#include "NtpClient.h"
#include "ScheduleImage.h"

#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QSplitter>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <climits>

// The generator can find millions of schedules; we only keep this many to browse.
static const int MaxSchedulesToKeep = 500;

// Shift-day checkboxes, in the order they appear in the toolbar.
static const int WeekdayOrder[] = {Qt::Sunday, Qt::Monday, Qt::Tuesday, Qt::Wednesday,
                                   Qt::Thursday, Qt::Friday, Qt::Saturday};

static const QColor AvailableColor(46, 125, 50);
static const QColor ShortStaffedColor(122, 90, 0);
static const QColor WarningTextColor(255, 193, 7);

static QString availabilitySettingsKey(const QDate &month)
{
    return "availability/" + month.toString("yyyy-MM");
}

static QString formatLargeCount(double count)
{
    if (count < 1e15)
        return QLocale().toString(qint64(count));
    return QString::number(count, 'g', 3);
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle("AV Scheduler");
    loadSettings();

    QWidget *central = new QWidget;
    QVBoxLayout *layout = new QVBoxLayout(central);
    layout->addWidget(createMonthBar());

    QTabWidget *tabs = new QTabWidget;
    tabs->addTab(createAvailabilityTab(), "Volunteers && Availability");
    tabs->addTab(createSchedulesTab(), "Schedules");
    layout->addWidget(tabs);
    setCentralWidget(central);

    m_timeSourceLabel = new QLabel("Checking network time...");
    statusBar()->addWidget(m_timeSourceLabel);

    const QByteArray geometry = QSettings().value("windowGeometry").toByteArray();
    if (geometry.isEmpty())
        resize(1000, 650);
    else
        restoreGeometry(geometry);

    // Start on the system clock's month, then switch to the NTP month once it answers.
    showMonth(QDate::currentDate());

    m_ntpClient = new NtpClient(this);
    connect(m_ntpClient, &NtpClient::finished, this, &MainWindow::onNetworkTime);
    m_ntpClient->requestTime();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    QSettings().setValue("windowGeometry", saveGeometry());
    QMainWindow::closeEvent(event);
}

// ---------------------------------------------------------------------------
// Widget construction
// ---------------------------------------------------------------------------

QWidget *MainWindow::createMonthBar()
{
    QWidget *bar = new QWidget;
    QHBoxLayout *layout = new QHBoxLayout(bar);
    layout->setContentsMargins(0, 0, 0, 0);

    QPushButton *previousButton = new QPushButton("◀");
    QPushButton *nextButton = new QPushButton("▶");
    previousButton->setFixedWidth(40);
    nextButton->setFixedWidth(40);
    previousButton->setToolTip("Previous month");
    nextButton->setToolTip("Next month");
    connect(previousButton, &QPushButton::clicked, this, [this]() {
        m_userChangedMonth = true;
        showMonth(m_month.addMonths(-1));
    });
    connect(nextButton, &QPushButton::clicked, this, [this]() {
        m_userChangedMonth = true;
        showMonth(m_month.addMonths(1));
    });

    m_monthLabel = new QLabel;
    QFont monthFont = m_monthLabel->font();
    monthFont.setPointSize(monthFont.pointSize() + 5);
    monthFont.setBold(true);
    m_monthLabel->setFont(monthFont);
    m_monthLabel->setMinimumWidth(220);
    m_monthLabel->setAlignment(Qt::AlignCenter);

    layout->addWidget(previousButton);
    layout->addWidget(m_monthLabel);
    layout->addWidget(nextButton);
    layout->addStretch();
    layout->addWidget(new QLabel("Shift days:"));

    for (int weekday : WeekdayOrder) {
        QCheckBox *checkBox = new QCheckBox(QLocale().dayName(weekday, QLocale::ShortFormat));
        checkBox->setChecked(m_shiftWeekdays.contains(weekday));
        connect(checkBox, &QCheckBox::toggled, this, &MainWindow::onShiftWeekdaysChanged);
        m_weekdayCheckBoxes.insert(weekday, checkBox);
        layout->addWidget(checkBox);
    }
    return bar;
}

QWidget *MainWindow::createAvailabilityTab()
{
    QWidget *tab = new QWidget;
    QHBoxLayout *layout = new QHBoxLayout(tab);

    // Left: volunteer list
    QWidget *volunteerPanel = new QWidget;
    volunteerPanel->setFixedWidth(240);
    QVBoxLayout *volunteerLayout = new QVBoxLayout(volunteerPanel);
    volunteerLayout->setContentsMargins(0, 0, 0, 0);

    m_volunteerList = new QListWidget;
    m_volunteerList->addItems(m_volunteers);

    m_newVolunteerEdit = new QLineEdit;
    m_newVolunteerEdit->setPlaceholderText("New volunteer name");
    QPushButton *addButton = new QPushButton("Add");
    QPushButton *removeButton = new QPushButton("Remove Selected");
    connect(m_newVolunteerEdit, &QLineEdit::returnPressed, this, &MainWindow::addVolunteer);
    connect(addButton, &QPushButton::clicked, this, &MainWindow::addVolunteer);
    connect(removeButton, &QPushButton::clicked, this, &MainWindow::removeSelectedVolunteer);

    QHBoxLayout *addRow = new QHBoxLayout;
    addRow->addWidget(m_newVolunteerEdit);
    addRow->addWidget(addButton);

    volunteerLayout->addWidget(new QLabel("<b>Volunteers</b>"));
    volunteerLayout->addWidget(m_volunteerList);
    volunteerLayout->addLayout(addRow);
    volunteerLayout->addWidget(removeButton);

    // Right: availability grid
    QWidget *availabilityPanel = new QWidget;
    QVBoxLayout *availabilityLayout = new QVBoxLayout(availabilityPanel);
    availabilityLayout->setContentsMargins(0, 0, 0, 0);

    m_availabilityTable = new QTableWidget;
    m_availabilityTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_availabilityTable->setSelectionMode(QAbstractItemView::NoSelection);
    m_availabilityTable->setFocusPolicy(Qt::NoFocus);
    m_availabilityTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_availabilityTable->horizontalHeader()->setMinimumSectionSize(90);
    m_availabilityTable->horizontalHeader()->setSectionsClickable(true);
    m_availabilityTable->verticalHeader()->setSectionsClickable(true);
    connect(m_availabilityTable, &QTableWidget::cellClicked, this, &MainWindow::onAvailabilityCellClicked);
    connect(m_availabilityTable->horizontalHeader(), &QHeaderView::sectionClicked, this, &MainWindow::toggleWholeDate);
    connect(m_availabilityTable->verticalHeader(), &QHeaderView::sectionClicked, this, &MainWindow::toggleWholeVolunteer);

    QLabel *hint = new QLabel("Click a cell to mark someone available. Click a date or a name to toggle the whole column or row.");
    hint->setWordWrap(true);
    availabilityLayout->addWidget(hint);
    availabilityLayout->addWidget(m_availabilityTable);

    layout->addWidget(volunteerPanel);
    layout->addWidget(availabilityPanel, 1);
    return tab;
}

QWidget *MainWindow::createSchedulesTab()
{
    QWidget *tab = new QWidget;
    QVBoxLayout *layout = new QVBoxLayout(tab);

    // Top row: generator options
    m_maxShiftsSpin = new QSpinBox;
    m_maxShiftsSpin->setRange(0, 31);
    m_maxShiftsSpin->setSpecialValueText("No limit");
    m_maxShiftsSpin->setValue(QSettings().value("maxShiftsPerPerson", 0).toInt());
    connect(m_maxShiftsSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int value) {
        QSettings().setValue("maxShiftsPerPerson", value);
        clearSchedules("Settings changed. Click Generate to rebuild schedules.");
    });

    QPushButton *generateButton = new QPushButton("Generate Schedules");
    connect(generateButton, &QPushButton::clicked, this, &MainWindow::generateAndShowSchedules);

    m_generateSummaryLabel = new QLabel;

    QHBoxLayout *optionsRow = new QHBoxLayout;
    optionsRow->addWidget(new QLabel("Max shifts per person:"));
    optionsRow->addWidget(m_maxShiftsSpin);
    optionsRow->addWidget(generateButton);
    optionsRow->addSpacing(12);
    optionsRow->addWidget(m_generateSummaryLabel, 1);
    layout->addLayout(optionsRow);

    // Left: list of schedules. Right: preview of the selected one.
    m_scheduleList = new QListWidget;
    connect(m_scheduleList, &QListWidget::currentRowChanged, this, &MainWindow::showSchedule);

    m_warningLabel = new QLabel;
    m_warningLabel->setWordWrap(true);
    m_warningLabel->setStyleSheet(QString("color: %1; font-weight: bold;").arg(WarningTextColor.name()));
    m_warningLabel->hide();

    m_schedulePreview = new QTableWidget(0, 2);
    m_schedulePreview->setHorizontalHeaderLabels({"Date", "Volunteers"});
    m_schedulePreview->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_schedulePreview->setSelectionMode(QAbstractItemView::NoSelection);
    m_schedulePreview->verticalHeader()->hide();
    m_schedulePreview->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_schedulePreview->horizontalHeader()->setStretchLastSection(true);

    m_shiftCountsLabel = new QLabel;
    m_shiftCountsLabel->setWordWrap(true);

    m_exportButton = new QPushButton("Export as Image...");
    connect(m_exportButton, &QPushButton::clicked, this, &MainWindow::exportSelectedSchedule);

    QWidget *previewPanel = new QWidget;
    QVBoxLayout *previewLayout = new QVBoxLayout(previewPanel);
    previewLayout->setContentsMargins(0, 0, 0, 0);
    previewLayout->addWidget(m_warningLabel);
    previewLayout->addWidget(m_schedulePreview, 1);
    previewLayout->addWidget(m_shiftCountsLabel);
    previewLayout->addWidget(m_exportButton, 0, Qt::AlignRight);

    QSplitter *splitter = new QSplitter;
    splitter->addWidget(m_scheduleList);
    splitter->addWidget(previewPanel);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({320, 680});
    layout->addWidget(splitter, 1);

    return tab;
}

// ---------------------------------------------------------------------------
// Month / date handling
// ---------------------------------------------------------------------------

void MainWindow::onNetworkTime(const QDateTime &now, bool fromNetwork)
{
    const QString today = QLocale().toString(now.date(), QLocale::LongFormat);
    if (fromNetwork)
        m_timeSourceLabel->setText("Today is " + today + " (from network time, pool.ntp.org)");
    else
        m_timeSourceLabel->setText("Today is " + today + " (network time unavailable, using this computer's clock)");

    if (!m_userChangedMonth)
        showMonth(now.date());
}

void MainWindow::showMonth(const QDate &anyDayInMonth)
{
    m_month = QDate(anyDayInMonth.year(), anyDayInMonth.month(), 1);
    m_monthLabel->setText(QLocale().toString(m_month, "MMMM yyyy"));
    loadAvailabilityForMonth();
    rebuildAvailabilityTable();
    clearSchedules("Click Generate to build schedules for " + QLocale().toString(m_month, "MMMM") + ".");
}

void MainWindow::onShiftWeekdaysChanged()
{
    m_shiftWeekdays.clear();
    for (int weekday : WeekdayOrder) {
        if (m_weekdayCheckBoxes.value(weekday)->isChecked())
            m_shiftWeekdays.append(weekday);
    }
    saveShiftSettings();
    rebuildAvailabilityTable();
    clearSchedules("Shift days changed. Click Generate to rebuild schedules.");
}

QVector<QDate> MainWindow::shiftDatesForMonth() const
{
    QVector<QDate> dates;
    for (int day = 1; day <= m_month.daysInMonth(); ++day) {
        const QDate date(m_month.year(), m_month.month(), day);
        if (m_shiftWeekdays.contains(date.dayOfWeek()))
            dates.append(date);
    }
    return dates;
}

// ---------------------------------------------------------------------------
// Volunteers and availability
// ---------------------------------------------------------------------------

void MainWindow::addVolunteer()
{
    const QString name = m_newVolunteerEdit->text().trimmed();
    if (name.isEmpty())
        return;
    if (m_volunteers.contains(name, Qt::CaseInsensitive)) {
        QMessageBox::information(this, "Already Added", name + " is already on the list.");
        return;
    }

    m_volunteers.append(name);
    m_availability.insert(name, QSet<int>());
    m_volunteerList->addItem(name);
    m_newVolunteerEdit->clear();
    saveVolunteers();
    rebuildAvailabilityTable();
    clearSchedules("Volunteers changed. Click Generate to rebuild schedules.");
}

void MainWindow::removeSelectedVolunteer()
{
    const int row = m_volunteerList->currentRow();
    if (row < 0)
        return;

    const QString name = m_volunteers[row];
    if (QMessageBox::question(this, "Remove Volunteer", "Remove " + name + " from the team?") != QMessageBox::Yes)
        return;

    m_volunteers.removeAt(row);
    m_availability.remove(name);
    delete m_volunteerList->takeItem(row);
    saveVolunteers();
    saveAvailabilityForMonth();
    rebuildAvailabilityTable();
    clearSchedules("Volunteers changed. Click Generate to rebuild schedules.");
}

bool MainWindow::isAvailable(const QString &name, const QDate &date) const
{
    return m_availability.value(name).contains(date.day());
}

void MainWindow::setAvailable(const QString &name, const QDate &date, bool available)
{
    if (available)
        m_availability[name].insert(date.day());
    else
        m_availability[name].remove(date.day());
}

void MainWindow::onAvailabilityCellClicked(int row, int column)
{
    const QString &name = m_volunteers[row];
    const QDate &date = m_columnDates[column];
    setAvailable(name, date, !isAvailable(name, date));
    saveAvailabilityForMonth();
    refreshAvailabilityCell(row, column);
    refreshDateHeader(column);
    clearSchedules("Availability changed. Click Generate to rebuild schedules.");
}

void MainWindow::toggleWholeDate(int column)
{
    const QDate &date = m_columnDates[column];
    bool everyoneAvailable = true;
    for (const QString &name : m_volunteers)
        everyoneAvailable = everyoneAvailable && isAvailable(name, date);

    for (int row = 0; row < m_volunteers.size(); ++row) {
        setAvailable(m_volunteers[row], date, !everyoneAvailable);
        refreshAvailabilityCell(row, column);
    }
    refreshDateHeader(column);
    saveAvailabilityForMonth();
    clearSchedules("Availability changed. Click Generate to rebuild schedules.");
}

void MainWindow::toggleWholeVolunteer(int row)
{
    const QString &name = m_volunteers[row];
    bool availableEveryDate = true;
    for (const QDate &date : m_columnDates)
        availableEveryDate = availableEveryDate && isAvailable(name, date);

    for (int column = 0; column < m_columnDates.size(); ++column) {
        setAvailable(name, m_columnDates[column], !availableEveryDate);
        refreshAvailabilityCell(row, column);
        refreshDateHeader(column);
    }
    saveAvailabilityForMonth();
    clearSchedules("Availability changed. Click Generate to rebuild schedules.");
}

void MainWindow::rebuildAvailabilityTable()
{
    m_columnDates = shiftDatesForMonth();

    m_availabilityTable->clear();
    m_availabilityTable->setRowCount(m_volunteers.size());
    m_availabilityTable->setColumnCount(m_columnDates.size());
    m_availabilityTable->setVerticalHeaderLabels(m_volunteers);

    for (int column = 0; column < m_columnDates.size(); ++column) {
        m_availabilityTable->setHorizontalHeaderItem(column, new QTableWidgetItem);
        refreshDateHeader(column);
        for (int row = 0; row < m_volunteers.size(); ++row)
            refreshAvailabilityCell(row, column);
    }
}

void MainWindow::refreshAvailabilityCell(int row, int column)
{
    QTableWidgetItem *item = m_availabilityTable->item(row, column);
    if (!item) {
        item = new QTableWidgetItem;
        item->setTextAlignment(Qt::AlignCenter);
        item->setFlags(Qt::ItemIsEnabled);
        m_availabilityTable->setItem(row, column, item);
    }

    if (isAvailable(m_volunteers[row], m_columnDates[column])) {
        item->setText("✓");
        item->setBackground(AvailableColor);
        item->setForeground(Qt::white);
    } else {
        item->setText("");
        item->setData(Qt::BackgroundRole, QVariant());
    }
}

void MainWindow::refreshDateHeader(int column)
{
    const QDate &date = m_columnDates[column];
    int availableCount = 0;
    for (const QString &name : m_volunteers) {
        if (isAvailable(name, date))
            ++availableCount;
    }

    QTableWidgetItem *header = m_availabilityTable->horizontalHeaderItem(column);
    header->setText(QLocale().toString(date, "ddd d") + QString("\n%1 available").arg(availableCount));
    if (availableCount < PeoplePerShift) {
        header->setForeground(WarningTextColor);
        header->setToolTip("Not enough people available for a full shift");
    } else {
        header->setData(Qt::ForegroundRole, QVariant());
        header->setToolTip(QString());
    }
}

// ---------------------------------------------------------------------------
// Schedules
// ---------------------------------------------------------------------------

void MainWindow::generateAndShowSchedules()
{
    const QVector<QDate> dates = shiftDatesForMonth();
    if (dates.isEmpty()) {
        clearSchedules("No shift days this month. Pick at least one shift day at the top.");
        return;
    }
    if (m_volunteers.isEmpty()) {
        clearSchedules("Add some volunteers first.");
        return;
    }

    QVector<ShiftSlot> shiftSlots;
    m_scheduledVolunteers.clear();
    for (const QDate &date : dates) {
        ShiftSlot slot;
        slot.date = date;
        for (const QString &name : m_volunteers) {
            if (isAvailable(name, date))
                slot.available.append(name);
        }
        shiftSlots.append(slot);
    }
    for (const QString &name : m_volunteers) {
        for (const ShiftSlot &slot : shiftSlots) {
            if (slot.available.contains(name)) {
                m_scheduledVolunteers.append(name);
                break;
            }
        }
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);
    const GeneratorResult result = generateSchedules(shiftSlots, m_maxShiftsSpin->value(), MaxSchedulesToKeep);
    QApplication::restoreOverrideCursor();

    if (result.schedules.isEmpty()) {
        clearSchedules("No valid schedules found. Try raising (or removing) the max shifts per person.");
        return;
    }

    clearSchedules(QString());
    m_schedules = result.schedules;

    QString summary = QString("%1 schedule(s), most balanced first.").arg(m_schedules.size());
    if (result.searchWasCapped)
        summary = QString("Showing %1 of about %2 possible schedules, most balanced first.")
                      .arg(m_schedules.size())
                      .arg(formatLargeCount(result.possibleCombinations));
    m_generateSummaryLabel->setText(summary);

    for (int i = 0; i < m_schedules.size(); ++i) {
        const QHash<QString, int> counts = countShiftsPerPerson(m_schedules[i]);
        int fewest = m_scheduledVolunteers.isEmpty() ? 0 : INT_MAX;
        int most = 0;
        for (const QString &name : m_scheduledVolunteers) {
            fewest = qMin(fewest, counts.value(name));
            most = qMax(most, counts.value(name));
        }

        QString text = QString("Schedule %1   ·   ").arg(i + 1);
        if (fewest == most)
            text += QString("%1 shifts each").arg(most);
        else
            text += QString("%1-%2 shifts each").arg(fewest).arg(most);

        const int shortStaffed = countShortStaffedShifts(m_schedules[i]);
        if (shortStaffed > 0)
            text += QString("   ⚠ %1 short").arg(shortStaffed);
        m_scheduleList->addItem(text);
    }
    m_scheduleList->setCurrentRow(0);
}

void MainWindow::clearSchedules(const QString &message)
{
    m_schedules.clear();
    m_scheduleList->clear();
    m_schedulePreview->setRowCount(0);
    m_warningLabel->hide();
    m_shiftCountsLabel->clear();
    m_exportButton->setEnabled(false);
    m_generateSummaryLabel->setText(message);
}

void MainWindow::showSchedule(int index)
{
    if (index < 0 || index >= m_schedules.size())
        return;

    const Schedule &schedule = m_schedules[index];
    m_schedulePreview->setRowCount(schedule.size());

    QStringList shortStaffedDates;
    for (int row = 0; row < schedule.size(); ++row) {
        const Shift &shift = schedule[row];
        QTableWidgetItem *dateItem = new QTableWidgetItem(QLocale().toString(shift.date, "dddd, MMMM d"));
        QTableWidgetItem *peopleItem = new QTableWidgetItem(
            shift.people.isEmpty() ? QString("No one available") : shift.people.join(" & "));

        if (shift.isShortStaffed()) {
            dateItem->setBackground(ShortStaffedColor);
            peopleItem->setBackground(ShortStaffedColor);
            peopleItem->setText("⚠ " + peopleItem->text());
            shortStaffedDates.append(QString("%1 (%2 of %3)")
                                         .arg(QLocale().toString(shift.date, "ddd MMM d"))
                                         .arg(shift.people.size())
                                         .arg(PeoplePerShift));
        }
        m_schedulePreview->setItem(row, 0, dateItem);
        m_schedulePreview->setItem(row, 1, peopleItem);
    }

    m_warningLabel->setText("⚠ Not enough volunteers for a full shift on: " + shortStaffedDates.join(", "));
    m_warningLabel->setVisible(!shortStaffedDates.isEmpty());

    const QHash<QString, int> counts = countShiftsPerPerson(schedule);
    QStringList countTexts;
    for (const QString &name : m_scheduledVolunteers)
        countTexts.append(QString("%1: %2").arg(name).arg(counts.value(name)));
    m_shiftCountsLabel->setText("Shifts per person:   " + countTexts.join("   ·   "));

    m_exportButton->setEnabled(true);
}

void MainWindow::exportSelectedSchedule()
{
    const int index = m_scheduleList->currentRow();
    if (index < 0 || index >= m_schedules.size())
        return;

    QSettings settings;
    const QString folder = settings.value("lastExportFolder", QDir::homePath()).toString();
    const QString suggestedName = QString("AV Schedule %1.png").arg(m_month.toString("yyyy-MM"));
    QString path = QFileDialog::getSaveFileName(this, "Export Schedule", QDir(folder).filePath(suggestedName),
                                                "PNG Image (*.png)");
    if (path.isEmpty())
        return;
    if (!path.endsWith(".png", Qt::CaseInsensitive))
        path += ".png";

    const QString title = "AV Schedule - " + QLocale().toString(m_month, "MMMM yyyy");
    const QImage image = renderScheduleImage(m_schedules[index], title);
    if (!image.save(path)) {
        QMessageBox::warning(this, "Export Failed", "Couldn't save the image to:\n" + path);
        return;
    }

    settings.setValue("lastExportFolder", QFileInfo(path).absolutePath());
    statusBar()->showMessage("Saved " + path, 5000);
}

// ---------------------------------------------------------------------------
// Persistence
// ---------------------------------------------------------------------------

void MainWindow::loadSettings()
{
    QSettings settings;
    m_volunteers = settings.value("volunteers").toStringList();

    m_shiftWeekdays.clear();
    const QVariantList weekdays = settings.value("shiftWeekdays", QVariantList{int(Qt::Sunday)}).toList();
    for (const QVariant &weekday : weekdays)
        m_shiftWeekdays.append(weekday.toInt());
}

void MainWindow::loadAvailabilityForMonth()
{
    m_availability.clear();
    const QVariantMap stored = QSettings().value(availabilitySettingsKey(m_month)).toMap();
    for (const QString &name : m_volunteers) {
        QSet<int> days;
        for (const QVariant &day : stored.value(name).toList())
            days.insert(day.toInt());
        m_availability.insert(name, days);
    }
}

void MainWindow::saveVolunteers()
{
    QSettings().setValue("volunteers", m_volunteers);
}

void MainWindow::saveShiftSettings()
{
    QVariantList weekdays;
    for (int weekday : m_shiftWeekdays)
        weekdays.append(weekday);
    QSettings().setValue("shiftWeekdays", weekdays);
}

void MainWindow::saveAvailabilityForMonth()
{
    QVariantMap stored;
    for (const QString &name : m_volunteers) {
        QList<int> days = m_availability.value(name).values();
        std::sort(days.begin(), days.end());

        QVariantList dayList;
        for (int day : days)
            dayList.append(day);
        stored.insert(name, dayList);
    }
    QSettings().setValue(availabilitySettingsKey(m_month), stored);
}
