/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KISSTUDIOTOOLS_H
#define KISSTUDIOTOOLS_H

#include <QVariant>

#include <KisActionPlugin.h>

class KisStudioColorDrop;
class KisStudioPaperPanel;

/// Actions of paper and QuickShape, and dragging colours from the toolbar
class KisStudioTools : public KisActionPlugin
{
    Q_OBJECT
public:
    KisStudioTools(QObject *parent, const QVariantList &);

private Q_SLOTS:
    void slotConnectColorButton();
    void slotViewChanged();
    void slotUpdateActions();

private:
    KisAction *m_quickShape;
    KisAction *m_straightRuler;
    KisAction *m_paperEnabled;
    KisStudioColorDrop *m_colorDrop;
    KisStudioPaperPanel *m_paperPanel;
};

#endif // KISSTUDIOTOOLS_H
