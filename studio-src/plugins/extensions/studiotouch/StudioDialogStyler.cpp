/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "StudioDialogStyler.h"

#include <QApplication>
#include <QDialog>
#include <QEvent>
#include <QMenu>
#include <QScreen>

namespace {
const char *STYLED = "studioTouchStyled";

// Sizes only. Colours stay with Krita's theme.
const char *SHEET = R"(
QMenu::item { padding: 10px 36px 10px 34px; }
QMenu::icon { left: 10px; }
QMenu::separator { height: 1px; margin: 4px 10px; background: rgba(128,128,128,90); }
QDialog QDialogButtonBox QPushButton { min-height: 36px; min-width: 96px; }
QDialog QPushButton { min-height: 32px; }
QDialog QComboBox { min-height: 32px; }
QDialog QLineEdit { min-height: 30px; }
QDialog QCheckBox, QDialog QRadioButton { min-height: 32px; spacing: 10px; }
QDialog QCheckBox::indicator, QDialog QRadioButton::indicator { width: 22px; height: 22px; }
QDialog QTabBar::tab { min-height: 34px; padding-left: 14px; padding-right: 14px; }
QDialog QTreeView::item { min-height: 34px; }
)";
}

StudioDialogStyler::StudioDialogStyler(QObject *parent)
    : QObject(parent)
{
}

void StudioDialogStyler::setEnabled(bool enabled)
{
    if (m_enabled == enabled) {
        return;
    }
    m_enabled = enabled;
    if (enabled) {
        qApp->installEventFilter(this);
    } else {
        qApp->removeEventFilter(this);
    }
}

bool StudioDialogStyler::eventFilter(QObject *watched, QEvent *event)
{
    // Polish comes before the first show, so the dialog is laid out once.
    // (This filter sees every event in the application: keep the test cheap.)
    if (event->type() == QEvent::Polish && watched->isWidgetType()) {
        QWidget *widget = static_cast<QWidget *>(watched);
        const bool target = widget->isWindow()
            && (qobject_cast<QDialog *>(widget) || qobject_cast<QMenu *>(widget));
        if (target && !widget->property(STYLED).toBool()) {
            widget->setProperty(STYLED, true);
            widget->setStyleSheet(widget->styleSheet() + QLatin1String(SHEET));
        }
    }
    return false;
}
