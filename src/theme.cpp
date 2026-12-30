#include "theme.h"
#include <QApplication>
#include <QFont>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <iterator>

namespace ap {

void applyTheme(QApplication& application)
{
    application.setStyle("Fusion");
    application.setFont(QFont("Microsoft YaHei UI", 10));
    application.setStyleSheet(QString::fromUtf8(R"(
        QWidget { color: #1E293B; }
        QMainWindow {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #F4F7FF, stop:0.55 #F8FAFF, stop:1 #F1F5FF);
        }
        QDialog#palette { background: #F4F7FF; }
        QLabel { background: transparent; }
        QLabel#brand { font-size: 24px; font-weight: 800; color: #312E81; }
        QLabel#eyebrow { font-size: 10px; font-weight: 700; color: #6366F1; }
        QLabel#subtitle { color: #64748B; font-size: 11px; }
        QLabel#section { font-size: 15px; font-weight: 700; color: #1E1B4B; }
        QLabel#status, QLabel#settingsStatus { color: #475569; font-size: 11px; }
        QLabel#hint { color: #64748B; font-size: 10px; }
        QLabel#badge { background: #E0E7FF; color: #4338CA; padding: 6px 10px; border-radius: 10px; font-size: 10px; font-weight: 600; }

        QDialog#settingsWindow { background: white; }
        QListWidget#settingsCategories { background: #e3e3e3; padding-top: 6px; }
        QFrame#settingsSidebar { background: #efefef; border-right: 1px solid #e6e6e6; }
        QLineEdit#settingsSearch {
            border: 1px solid #c6cbd0; border-radius: 3px; padding: 4px 7px; min-height: 18px;
        }
        QLineEdit#settingsSearch:focus { border-color: #477de8; }
        QListWidget#settingsPages::item {
            color: #252525; background: transparent; padding: 0 8px;
            margin: 0; border: none; border-radius: 0; min-height: 34px;
        }
        QListWidget#settingsPages::item:hover { color: #131313; background: #e5e5e5; }
        QListWidget#settingsPages::item:selected {
            color: #111; font-weight: 600; background: white;
        }
        QListWidget#settingsPages::item:selected:focus { border: 1px dotted #888; }
        QFrame#settingsHero { background: white; border-bottom: 1px solid #e4e4e4; }
        QLabel#heroTitle {
            font-size: 14px; color: #222; padding: 9px 13px 6px; border-bottom: 2px solid #346bec;
        }
        QLabel#heroSubtitle { color: #505962; padding: 9px 15px; background: #f2f7ff; }
        QToolButton#settingsPageHelp {
            background: transparent; color: #228fdc; border: none; font-weight: bold; font-size: 18px;
        }
        QToolButton#settingsPageHelp:hover, QToolButton#settingsPageHelp:checked { background: #e8f4ff; }
        QPushButton#settingsGuideButton, QPushButton#settingsApply, QPushButton#settingsClose {
            color: #212121; padding: 4px 12px; border: 1px solid #c6cbd0; border-radius: 3px;
        }
        QPushButton#settingsApply:hover, QPushButton#settingsClose:hover, QPushButton#settingsGuideButton:hover {
            background: #f1f7ff; border-color: #4479ce;
        }

        QFrame#surface {
            background: #FFFFFF;
            border: 1px solid #E2E8F5;
            border-radius: 16px;
        }
        QFrame#stepSurface {
            background: #F8FAFF;
            border: 1px solid #E0E7FF;
            border-radius: 12px;
        }

        QPushButton {
            background: #FFFFFF;
            border: 1px solid #D8E2F3;
            border-radius: 9px;
            padding: 7px 13px;
            color: #1E293B;
            font-weight: 500;
        }
        QPushButton:hover {
            background: #EEF2FF;
            border-color: #818CF8;
            color: #312E81;
        }
        QPushButton:pressed {
            background: #E0E7FF;
            border-color: #6366F1;
        }
        QPushButton:disabled {
            color: #94A3B8;
            background: #F1F5F9;
            border-color: #E2E8F0;
        }
        QPushButton#primary, QPushButton[accentRole="primary"] {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #4F46E5, stop:1 #6366F1);
            border: 1px solid #4F46E5;
            color: #FFFFFF;
            font-weight: 600;
        }
        QPushButton#primary:hover, QPushButton[accentRole="primary"]:hover {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #4338CA, stop:1 #4F46E5);
            border-color: #4338CA;
            color: #FFFFFF;
        }
        QPushButton#primary:pressed, QPushButton[accentRole="primary"]:pressed {
            background: #3730A3;
            color: #FFFFFF;
        }
        QPushButton#primary:disabled, QPushButton[accentRole="primary"]:disabled {
            background: #A5B4FC;
            border-color: #A5B4FC;
            color: #F8FAFC;
        }
        QPushButton[accentRole="accent"] {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #0EA5E9, stop:1 #06B6D4);
            border: 1px solid #0284C7;
            color: #FFFFFF;
            font-weight: 600;
        }
        QPushButton[accentRole="accent"]:hover {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #0284C7, stop:1 #0891B2);
            color: #FFFFFF;
        }
        QPushButton[guidePill="true"] {
            background: #EEF2FF;
            border: 1px solid #C7D2FE;
            border-radius: 14px;
            padding: 5px 12px;
            color: #3730A3;
            font-size: 11.5px;
            font-weight: 600;
        }
        QPushButton[guidePill="true"]:hover {
            background: #4F46E5;
            border-color: #4F46E5;
            color: #FFFFFF;
        }
        QPushButton#danger {
            color: #DC2626;
            border-color: #FECACA;
            background: #FEF2F2;
        }
        QPushButton#danger:hover {
            background: #FEE2E2;
            border-color: #F87171;
            color: #B91C1C;
        }
        QPushButton#tile {
            text-align: left;
            background: #FFFFFF;
            border: 1px solid #E1E7F5;
            border-radius: 13px;
            padding: 16px;
            font-size: 13px;
        }
        QPushButton#tile:hover {
            background: #EEF2FF;
            border-color: #818CF8;
        }

        QLineEdit, QPlainTextEdit, QComboBox, QSpinBox {
            background: #FFFFFF;
            border: 1px solid #CBD5E1;
            border-radius: 8px;
            padding: 6px 9px;
            selection-background-color: #C7D2FE;
            selection-color: #1E1B4B;
        }
        QLineEdit:hover, QPlainTextEdit:hover, QComboBox:hover, QSpinBox:hover {
            border-color: #94A3B8;
        }
        QLineEdit:focus, QPlainTextEdit:focus, QComboBox:focus, QSpinBox:focus {
            border: 1.5px solid #6366F1;
            background: #FFFFFF;
        }
        QComboBox::drop-down { border: none; width: 24px; }

        QListWidget {
            background: transparent;
            border: none;
            outline: none;
        }
        QListWidget::item {
            background: #FFFFFF;
            border: 1px solid #E2E8F5;
            border-radius: 10px;
            padding: 10px 12px;
            margin: 0px 0px 6px 0px;
            color: #334155;
        }
        QListWidget::item:hover {
            background: #EEF2FF;
            border-color: #C7D2FE;
            color: #312E81;
        }
        QListWidget::item:selected {
            color: #FFFFFF;
            font-weight: 600;
            background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #4F46E5, stop:1 #6366F1);
            border-color: #4F46E5;
        }

        QTableWidget {
            background: #FFFFFF;
            alternate-background-color: #F8FAFF;
            border: 1px solid #E2E8F5;
            border-radius: 10px;
            gridline-color: #E2E8F0;
            selection-background-color: #E0E7FF;
            selection-color: #1E1B4B;
        }
        QHeaderView::section {
            background: #EEF2FF;
            color: #312E81;
            font-weight: 600;
            padding: 6px 8px;
            border: none;
            border-bottom: 1px solid #C7D2FE;
            border-right: 1px solid #E0E7FF;
        }

        QTextBrowser#settingsGuideBrowser {
            background: #F8FAFF;
            border: 1px solid #E0E7FF;
            border-radius: 12px;
            padding: 6px;
        }

        QTabWidget::pane {
            border: 1px solid #E2E8F5;
            border-radius: 12px;
            background: #FFFFFF;
        }
        QTabBar::tab {
            background: #EEF2FF;
            color: #475569;
            padding: 7px 14px;
            border-top-left-radius: 8px;
            border-top-right-radius: 8px;
            margin-right: 4px;
        }
        QTabBar::tab:selected {
            background: #4F46E5;
            color: #FFFFFF;
            font-weight: 600;
        }

        QCheckBox { spacing: 7px; }
        QCheckBox::indicator {
            width: 17px;
            height: 17px;
            border-radius: 5px;
            border: 1.5px solid #94A3B8;
            background: #FFFFFF;
        }
        QCheckBox::indicator:hover { border-color: #6366F1; }
        QCheckBox::indicator:checked {
            background: #4F46E5;
            border-color: #4F46E5;
        }

        QScrollBar:vertical {
            background: transparent;
            width: 8px;
            margin: 2px;
        }
        QScrollBar::handle:vertical {
            background: #CBD5E1;
            border-radius: 4px;
            min-height: 28px;
        }
        QScrollBar::handle:vertical:hover { background: #818CF8; }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }

        QScrollArea { border: none; background: transparent; }
        QScrollArea > QWidget > QWidget { background: transparent; }
        QStatusBar { background: #EEF2FF; color: #3730A3; border-top: 1px solid #E0E7FF; }
        QToolTip { background: #1E1B4B; color: #FFFFFF; border: 1px solid #6366F1; border-radius: 6px; padding: 6px 9px; }
    )"));
}

QIcon appIcon()
{
    QPixmap image(64, 64);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    QLinearGradient grad(0, 0, 64, 64);
    grad.setColorAt(0.0, QColor("#4F46E5"));
    grad.setColorAt(0.55, QColor("#6366F1"));
    grad.setColorAt(1.0, QColor("#06B6D4"));
    painter.setBrush(grad);
    painter.drawRoundedRect(QRectF(0, 0, 64, 64), 17, 17);
    QPainterPath star;
    star.moveTo(34, 10); star.lineTo(25, 28); star.lineTo(11, 32);
    star.lineTo(25, 36); star.lineTo(30, 54); star.lineTo(39, 36);
    star.lineTo(53, 31); star.lineTo(39, 28); star.closeSubpath();
    painter.setBrush(Qt::white);
    painter.drawPath(star);
    return QIcon(image);
}

QIcon trayIcon(const QString& color)
{
    const bool monochrome=color=="white" || color=="black";
    QIcon icon;
    for(const int side:{16,20,24,32,48,64}){
        QPixmap image(side,side);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.scale(side/24.0,side/24.0);
        painter.setPen(Qt::NoPen);
        if(!monochrome){
            QLinearGradient gradient(0,0,23,23);
            gradient.setColorAt(0,QColor("#00aaff"));
            gradient.setColorAt(1,QColor("#0066ee"));
            painter.setBrush(gradient);
            painter.drawRoundedRect(QRectF(1,1,22,22),6,6);
            painter.translate(3,3);
            painter.scale(0.75,0.75);
        }
        painter.setBrush(color=="black"?Qt::black:Qt::white);
        const QPointF bolt[]={{11,1},{19,8},{15,10},{20,14},{4,23},{10,14},{5,10},{9,8},{5,5}};
        painter.drawPolygon(bolt,int(std::size(bolt)));
        painter.end();
        icon.addPixmap(image);
    }
    return icon;
}

} // namespace ap
