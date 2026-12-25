/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <KoDockFactoryBase.h>
#include <KoDockRegistry.h>
#include <kpluginfactory.h>

#include "KisStudioPaperDocker.h"

class KisStudioPaperDockFactory : public KoDockFactoryBase
{
public:
    QString id() const override { return QStringLiteral("StudioPaperDocker"); }

    QDockWidget *createDockWidget() override
    {
        KisStudioPaperDocker *docker = new KisStudioPaperDocker();
        docker->setObjectName(id());
        return docker;
    }

    DockPosition defaultDockPosition() const override { return DockMinimized; }
};

class KisStudioPaperDockerPlugin : public QObject
{
    Q_OBJECT
public:
    KisStudioPaperDockerPlugin(QObject *parent, const QVariantList &)
        : QObject(parent)
    {
        KoDockRegistry::instance()->add(new KisStudioPaperDockFactory());
    }
};

K_PLUGIN_FACTORY_WITH_JSON(KisStudioPaperDockerPluginFactory, "kritastudiopaperdocker.json",
                           registerPlugin<KisStudioPaperDockerPlugin>();)

#include "KisStudioPaperDockerPlugin.moc"
