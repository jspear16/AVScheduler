#pragma once

#include "ScheduleGenerator.h"

#include <QDate>
#include <QHash>
#include <QMainWindow>
#include <QSet>

class NtpClient;
class QCheckBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;
class QTableWidget;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    QWidget *createMonthBar();
    QWidget *createAvailabilityTab();
    QWidget *createSchedulesTab();

    // Month / date handling
    void onNetworkTime(const QDateTime &now, bool fromNetwork);
    void showMonth(const QDate &anyDayInMonth);
    void onShiftWeekdaysChanged();
    QVector<QDate> shiftDatesForMonth() const;

    // Volunteers and availability
    void addVolunteer();
    void removeSelectedVolunteer();
    bool isAvailable(const QString &name, const QDate &date) const;
    void setAvailable(const QString &name, const QDate &date, bool available);
    void onAvailabilityCellClicked(int row, int column);
    void toggleWholeDate(int column);
    void toggleWholeVolunteer(int row);
    void rebuildAvailabilityTable();
    void refreshAvailabilityCell(int row, int column);
    void refreshDateHeader(int column);

    // Schedules
    void generateAndShowSchedules();
    void clearSchedules(const QString &message);
    void showSchedule(int index);
    void exportSelectedSchedule();

    // Persistence (QSettings)
    void loadSettings();
    void loadAvailabilityForMonth();
    void saveVolunteers();
    void saveShiftSettings();
    void saveAvailabilityForMonth();

    NtpClient *m_ntpClient = nullptr;
    bool m_userChangedMonth = false;

    QDate m_month;                             // always the 1st of the displayed month
    QStringList m_volunteers;
    QList<int> m_shiftWeekdays;                // Qt::DayOfWeek values (1 = Monday ... 7 = Sunday)
    QHash<QString, QSet<int>> m_availability;  // volunteer -> available day numbers in m_month
    QVector<QDate> m_columnDates;              // date shown in each availability column
    QVector<Schedule> m_schedules;
    QStringList m_scheduledVolunteers;         // everyone available for at least one shift when generated

    QLabel *m_monthLabel = nullptr;
    QLabel *m_timeSourceLabel = nullptr;
    QHash<int, QCheckBox *> m_weekdayCheckBoxes;
    QLineEdit *m_newVolunteerEdit = nullptr;
    QListWidget *m_volunteerList = nullptr;
    QTableWidget *m_availabilityTable = nullptr;

    QSpinBox *m_maxShiftsSpin = nullptr;
    QLabel *m_generateSummaryLabel = nullptr;
    QListWidget *m_scheduleList = nullptr;
    QTableWidget *m_schedulePreview = nullptr;
    QLabel *m_warningLabel = nullptr;
    QLabel *m_shiftCountsLabel = nullptr;
    QPushButton *m_exportButton = nullptr;
};
