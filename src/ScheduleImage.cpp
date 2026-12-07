#include "ScheduleImage.h"

#include <QLocale>
#include <QPainter>

static const qreal PixelScale = 2.0; // render at 2x so the image stays crisp when shared
static const int ImageWidth = 640;
static const int Margin = 24;
static const int TitleHeight = 56;
static const int RowHeight = 40;
static const int DateColumnWidth = 220;
static const int CellPadding = 14;

static QString describePeople(const Shift &shift)
{
    if (shift.people.isEmpty())
        return "No one available";

    QString text = shift.people.join(" & ");
    if (shift.isShortStaffed())
        text += QString("  (needs %1 more)").arg(PeoplePerShift - shift.people.size());
    return text;
}

QImage renderScheduleImage(const Schedule &schedule, const QString &title)
{
    const int tableWidth = ImageWidth - 2 * Margin;
    const int tableTop = Margin + TitleHeight;
    const int imageHeight = tableTop + RowHeight * (schedule.size() + 1) + Margin;

    QImage image(int(ImageWidth * PixelScale), int(imageHeight * PixelScale), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);

    QPainter painter(&image);
    painter.scale(PixelScale, PixelScale);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::TextAntialiasing);

    QFont titleFont;
    titleFont.setPixelSize(24);
    titleFont.setBold(true);
    painter.setFont(titleFont);
    painter.setPen(QColor(30, 30, 30));
    painter.drawText(QRect(Margin, Margin, tableWidth, TitleHeight - 12), Qt::AlignLeft | Qt::AlignVCenter, title);

    QFont cellFont;
    cellFont.setPixelSize(16);
    QFont headerFont = cellFont;
    headerFont.setBold(true);

    const QRect dateCell(Margin, tableTop, DateColumnWidth, RowHeight);
    const QRect peopleCell(Margin + DateColumnWidth, tableTop, tableWidth - DateColumnWidth, RowHeight);

    // Header row
    painter.fillRect(QRect(Margin, tableTop, tableWidth, RowHeight), QColor(45, 45, 48));
    painter.setFont(headerFont);
    painter.setPen(Qt::white);
    painter.drawText(dateCell.adjusted(CellPadding, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, "Date");
    painter.drawText(peopleCell.adjusted(CellPadding, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, "Volunteers");

    // Shift rows
    painter.setFont(cellFont);
    const QLocale locale;
    for (int row = 0; row < schedule.size(); ++row) {
        const Shift &shift = schedule[row];
        const int offset = RowHeight * (row + 1);

        QColor background = (row % 2 == 0) ? QColor(255, 255, 255) : QColor(244, 244, 246);
        if (shift.isShortStaffed())
            background = QColor(255, 228, 168);
        painter.fillRect(QRect(Margin, tableTop + offset, tableWidth, RowHeight), background);

        painter.setPen(QColor(30, 30, 30));
        painter.drawText(dateCell.translated(0, offset).adjusted(CellPadding, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter,
                         locale.toString(shift.date, "dddd, MMMM d"));
        painter.drawText(peopleCell.translated(0, offset).adjusted(CellPadding, 0, -CellPadding, 0),
                         Qt::AlignLeft | Qt::AlignVCenter, describePeople(shift));
    }

    // Grid lines
    const int tableBottom = tableTop + RowHeight * (schedule.size() + 1);
    painter.setPen(QPen(QColor(200, 200, 204), 1));
    for (int row = 0; row <= schedule.size() + 1; ++row)
        painter.drawLine(Margin, tableTop + row * RowHeight, Margin + tableWidth, tableTop + row * RowHeight);
    painter.drawLine(Margin, tableTop, Margin, tableBottom);
    painter.drawLine(Margin + DateColumnWidth, tableTop, Margin + DateColumnWidth, tableBottom);
    painter.drawLine(Margin + tableWidth, tableTop, Margin + tableWidth, tableBottom);

    return image;
}
