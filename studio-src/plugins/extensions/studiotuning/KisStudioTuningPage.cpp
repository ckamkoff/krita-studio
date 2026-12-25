/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KisStudioTuningPage.h"

#include <QCheckBox>
#include <QClipboard>
#include <QGroupBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

#include <klocalizedstring.h>

#include <kis_icon_utils.h>

#include <KisStudioPen.h>
#include <KisStudioPerf.h>
#include <KisStudioStorage.h>
#include <KisStudioThermal.h>
#include <KisStudioTuning.h>

namespace
{

QLabel *wrappedLabel(const QString &text, QWidget *parent)
{
    QLabel *label = new QLabel(text, parent);
    label->setWordWrap(true);
    return label;
}

} // namespace

KisStudioTuningPage::KisStudioTuningPage(QWidget *parent)
    : KisPreferenceSet(parent)
{
    QScrollArea *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    QVBoxLayout *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(scroll);

    QWidget *page = new QWidget(scroll);
    QVBoxLayout *layout = new QVBoxLayout(page);
    scroll->setWidget(page);

    // Folder
    QGroupBox *folder = new QGroupBox(i18n("Krita Studio folder"), page);
    QVBoxLayout *folderLayout = new QVBoxLayout(folder);
    m_folderStatus = wrappedLabel(QString(), folder);
    m_folderButton = new QPushButton(i18n("Allow file access..."), folder);
    folderLayout->addWidget(m_folderStatus);
    folderLayout->addWidget(m_folderButton, 0, Qt::AlignLeft);
    layout->addWidget(folder);
    connect(m_folderButton, &QPushButton::clicked, this, []() { KisStudioStorage::requestAllFilesAccess(); });
    // Returning from Android's settings page
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive) updateFolderStatus();
    });

    // Switches
    QGroupBox *tuning = new QGroupBox(i18n("Tuning"), page);
    QVBoxLayout *tuningLayout = new QVBoxLayout(tuning);
    tuningLayout->addWidget(wrappedLabel(
        i18n("Each switch works on its own. Values you choose elsewhere in Krita's settings are kept."), tuning));
    Q_FOREACH (const KisStudioTuning::SwitchInfo &info, KisStudioTuning::switches()) {
        QCheckBox *box = new QCheckBox(info.title, tuning);
        QLabel *description = wrappedLabel(
            info.needsRestart ? i18n("%1 Takes effect after a restart.", info.description) : info.description, tuning);
        description->setIndent(24);
        QPalette dimmed = description->palette();
        QColor color = dimmed.color(QPalette::WindowText);
        color.setAlphaF(0.7);
        dimmed.setColor(QPalette::WindowText, color);
        description->setPalette(dimmed);
        tuningLayout->addWidget(box);
        tuningLayout->addWidget(description);
        m_switches.append(box);
    }
    layout->addWidget(tuning);

    // Measurements
    QGroupBox *measurements = new QGroupBox(i18n("Measurements"), page);
    QVBoxLayout *measurementsLayout = new QVBoxLayout(measurements);
    measurementsLayout->addWidget(wrappedLabel(
        i18n("To compare a switch: reset, paint for a minute, come back here and copy. Then change one switch, "
             "restart and repeat the same strokes. The time the display itself needs is not included."),
        measurements));
    m_report = wrappedLabel(QString(), measurements);
    measurementsLayout->addWidget(m_report);
    QHBoxLayout *buttons = new QHBoxLayout();
    QPushButton *copy = new QPushButton(i18n("Copy"), measurements);
    QPushButton *reset = new QPushButton(i18n("Reset"), measurements);
    buttons->addWidget(copy);
    buttons->addWidget(reset);
    buttons->addStretch();
    measurementsLayout->addLayout(buttons);
    layout->addWidget(measurements);
    layout->addStretch();

    connect(copy, &QPushButton::clicked, this, [this]() { QGuiApplication::clipboard()->setText(m_report->text()); });
    connect(reset, &QPushButton::clicked, this, [this]() {
        KisStudioPerf::resetReport();
        KisStudioThermal::resetReport();
        m_report->setText(KisStudioPerf::report());
    });

    loadPreferences();
}

QString KisStudioTuningPage::id()
{
    return "KritaStudioTuning";
}

QString KisStudioTuningPage::name()
{
    return header();
}

QString KisStudioTuningPage::header()
{
    return i18n("Krita Studio");
}

QIcon KisStudioTuningPage::icon()
{
    return KisIconUtils::loadIcon("config-performance");
}

void KisStudioTuningPage::savePreferences() const
{
    for (int i = 0; i < m_switches.size(); i++) {
        const KisStudioTuning::Switch id = KisStudioTuning::switches().at(i).id;
        if (KisStudioTuning::isEnabled(id) != m_switches[i]->isChecked()) {
            KisStudioTuning::setEnabled(id, m_switches[i]->isChecked());
        }
    }
    KisStudioTuning::applySettings();
    KisStudioPen::applySwitches();
    KisStudioThermal::applySwitches();
}

void KisStudioTuningPage::loadPreferences()
{
    for (int i = 0; i < m_switches.size(); i++) {
        m_switches[i]->setChecked(KisStudioTuning::isEnabled(KisStudioTuning::switches().at(i).id));
    }
    m_report->setText(KisStudioPerf::report());
    updateFolderStatus();
}

void KisStudioTuningPage::loadDefaultPreferences()
{
    for (int i = 0; i < m_switches.size(); i++) {
        m_switches[i]->setChecked(KisStudioTuning::switches().at(i).enabledByDefault);
    }
}

void KisStudioTuningPage::updateFolderStatus()
{
    const bool ready = KisStudioStorage::createFolders();
    m_folderButton->setVisible(!ready);
    m_folderStatus->setText(ready ? i18n("In use: %1", KisStudioStorage::rootFolder())
                                  : i18n("Not in use. With file access, autosaves go to a visible Krita Studio folder "
                                         "and your files open directly."));
}
