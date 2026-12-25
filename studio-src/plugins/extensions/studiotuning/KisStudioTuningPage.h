/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KISSTUDIOTUNINGPAGE_H
#define KISSTUDIOTUNINGPAGE_H

#include <QVector>

#include <kis_preference_set_registry.h>

class QCheckBox;
class QLabel;
class QPushButton;

/// Settings > Configure Krita > Krita Studio: the tuning switches, folder
/// access and the measurements.
class KisStudioTuningPage : public KisPreferenceSet
{
    Q_OBJECT
public:
    KisStudioTuningPage(QWidget *parent = nullptr);

    QString id() override;
    QString name() override;
    QString header() override;
    QIcon icon() override;

public Q_SLOTS:
    void savePreferences() const override;
    void loadPreferences() override;
    void loadDefaultPreferences() override;

private:
    void updateFolderStatus();

    QVector<QCheckBox *> m_switches; // same order as KisStudioTuning::switches()
    QLabel *m_folderStatus;
    QPushButton *m_folderButton;
    QLabel *m_report;
};

class KisStudioTuningPageFactory : public KisAbstractPreferenceSetFactory
{
public:
    KisPreferenceSet *createPreferenceSet() override { return new KisStudioTuningPage(); }
    QString id() const override { return "KritaStudioTuning"; }
};

#endif // KISSTUDIOTUNINGPAGE_H
