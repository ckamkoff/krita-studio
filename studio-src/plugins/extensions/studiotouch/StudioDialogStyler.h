/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef STUDIO_DIALOG_STYLER_H
#define STUDIO_DIALOG_STYLER_H

#include <QObject>

/**
 * Finger-sized controls in Krita's own dialogs and menus while the touch
 * layout is on (design section 10.1: "deep dialogs get touch restyling").
 * Works on each dialog as it opens, so desktop mode is untouched.
 */
class StudioDialogStyler : public QObject
{
    Q_OBJECT
public:
    explicit StudioDialogStyler(QObject *parent = nullptr);
    void setEnabled(bool enabled);
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    bool m_enabled {false};
};

#endif
