/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisStudioTools.h"

#include <QTimer>
#include <QUrl>
#include <QWidgetAction>

#include <kactioncollection.h>
#include <klocalizedstring.h>
#include <kpluginfactory.h>

#include <KisViewManager.h>
#include <kis_action.h>
#include <kis_canvas2.h>
#include <kis_image.h>
#include <widgets/KoDualColorButton.h>

#include <studio/KisStudioColorDrop.h>
#include <studio/KisStudioNotifier.h>
#include <studio/KisStudioPaper.h>
#include <studio/KisStudioPaperDecoration.h>
#include <studio/KisStudioQuickShape.h>

#include "KisStudioTouchPanels.h"

K_PLUGIN_FACTORY_WITH_JSON(KisStudioToolsFactory, "kritastudiotools.json", registerPlugin<KisStudioTools>();)

KisStudioTools::KisStudioTools(QObject *parent, const QVariantList &)
    : KisActionPlugin(parent)
    , m_quickShape(createAction("studio_quick_shape"))
    , m_straightRuler(createAction("studio_straight_ruler"))
    , m_paperEnabled(createAction("studio_paper_enabled"))
    , m_colorDrop(new KisStudioColorDrop(viewManager(), this))
    , m_paperPanel(new KisStudioPaperPanel(viewManager(), this))
{
    for (KisAction *action : {m_quickShape, m_straightRuler, m_paperEnabled}) {
        action->setCheckable(true);
    }

    // Shown under these headings in the Studio panel of the touch interface,
    // the first two with panels of their own instead of a switch
    m_paperEnabled->setProperty("studioTouchSection", i18n("Paper"));
    m_paperEnabled->setProperty("studioTouchPanel", QUrl("qrc:/studiotools/qml/PaperPanel.qml"));
    m_paperEnabled->setProperty("studioTouchObject", QVariant::fromValue<QObject *>(m_paperPanel));
    m_quickShape->setProperty("studioTouchSection", i18n("Shapes"));
    m_quickShape->setProperty("studioTouchPanel", QUrl("qrc:/studiotools/qml/ShapePanel.qml"));
    m_quickShape->setProperty("studioTouchObject", QVariant::fromValue<QObject *>(new KisStudioShapePanel(this)));
    m_quickShape->setProperty("studioTouchOrder", 1);
    m_straightRuler->setProperty("studioTouchSection", i18n("Shapes"));
    m_straightRuler->setProperty("studioTouchOrder", 2);

    connect(m_quickShape, &QAction::triggered, this, [](bool checked) {
        KisStudioQuickShapeConfig config = KisStudioQuickShapeConfig::load();
        config.enabled = checked;
        config.save();
    });
    connect(m_straightRuler, &QAction::triggered, this, [](bool checked) {
        KisStudioQuickShapeConfig config = KisStudioQuickShapeConfig::load();
        config.straightRuler = checked;
        config.save();
    });
    connect(m_paperEnabled, &QAction::triggered, this, [this](bool checked) {
        KisStudioPaper paper = KisStudioPaper::forImage(viewManager()->image());
        if (paper.isValid()) {
            paper.enabled = checked;
            KisStudioPaper::setForImage(viewManager()->image(), paper);
        }
        slotUpdateActions();
    });

    connect(KisStudioNotifier::instance(), &KisStudioNotifier::sigQuickShapeConfigChanged, this,
            &KisStudioTools::slotUpdateActions);
    connect(KisStudioNotifier::instance(), &KisStudioNotifier::sigPaperChanged, this,
            &KisStudioTools::slotUpdateActions);
    connect(viewManager(), SIGNAL(viewChanged()), SLOT(slotViewChanged()));

    // The toolbar is finished after the plugins are loaded
    QTimer::singleShot(0, this, SLOT(slotConnectColorButton()));
    slotUpdateActions();
}

void KisStudioTools::slotConnectColorButton()
{
    if (!viewManager()) return;
    const QWidgetAction *action = qobject_cast<QWidgetAction *>(viewManager()->actionCollection()->action("dual"));
    KoDualColorButton *button = action ? qobject_cast<KoDualColorButton *>(action->defaultWidget()) : nullptr;
    if (!button) return;

    m_colorDrop->addSource(button, [button](const QPoint &pos, KoColor *color) {
        // As in KoDualColorButton::metrics(); the other two corners swap and reset the colours
        const QRect foreground(0, 0, button->width() - 14, button->height() - 14);
        const QRect background = foreground.translated(14, 14);
        if (foreground.contains(pos)) {
            *color = button->foregroundColor();
        } else if (background.contains(pos)) {
            *color = button->backgroundColor();
        } else {
            return false;
        }
        return true;
    });
}

void KisStudioTools::slotViewChanged()
{
    if (viewManager()) {
        KisStudioPaperDecoration::ensureOnCanvas(viewManager()->canvasBase());
    }
    m_paperPanel->update();
    slotUpdateActions();
}

void KisStudioTools::slotUpdateActions()
{
    const KisStudioQuickShapeConfig config = KisStudioQuickShapeConfig::load();
    m_quickShape->setChecked(config.enabled);
    m_straightRuler->setChecked(config.straightRuler);

    const KisStudioPaper paper = KisStudioPaper::forImage(viewManager() ? viewManager()->image() : nullptr);
    m_paperEnabled->setChecked(paper.isActive());
}

#include "KisStudioTools.moc"
