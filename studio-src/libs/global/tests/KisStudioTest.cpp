/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KisStudioTest.h"

#include <cmath>

#include <QRegularExpression>
#include <QStandardPaths>
#include <QThread>

#include <simpletest.h>

#include <kconfiggroup.h>
#include <ksharedconfig.h>

#include <KisStudioPerf.h>
#include <KisStudioStorage.h>
#include <KisStudioThermal.h>
#include <KisStudioTuning.h>

using namespace KisStudioTuning;

namespace
{
KConfigGroup kritaSettings()
{
    return KSharedConfig::openConfig()->group("");
}
}

void KisStudioTest::init()
{
    QStandardPaths::setTestModeEnabled(true);
    KSharedConfig::openConfig()->group("KritaStudioTuning").deleteGroup();
    Q_FOREACH (const SwitchInfo &info, switches()) {
        Q_FOREACH (const Setting &setting, info.settings) {
            kritaSettings().deleteEntry(setting.key);
        }
    }
}

void KisStudioTest::testDefaultsAreWritten()
{
    applySettings();
    QCOMPARE(kritaSettings().readEntry("fpsLimit", 0), 120);
    QCOMPARE(kritaSettings().readEntry("memorySoftLimitPercent", 0.0), 40.0);
    QCOMPARE(kritaSettings().readEntry("levelOfDetailEnabled", false), true);
    QVERIFY(!kritaSettings().hasKey("tabletEventsDelay"));
    QVERIFY(isEnabled(ParallelLiquify));
    QVERIFY(!isEnabled(PredictedOutline));
}

void KisStudioTest::testUserValueWins()
{
    kritaSettings().writeEntry("fpsLimit", 60);
    applySettings();
    QCOMPARE(kritaSettings().readEntry("fpsLimit", 0), 60);

    // changed after we wrote it
    QCOMPARE(kritaSettings().readEntry("undoStackLimit", 0), 500);
    kritaSettings().writeEntry("undoStackLimit", 50);
    applySettings();
    setEnabled(UndoMemory, false);
    applySettings();
    QCOMPARE(kritaSettings().readEntry("undoStackLimit", 0), 50);
}

void KisStudioTest::testSwitchingOffRestoresStock()
{
    applySettings();
    setEnabled(LargeTextures, false);
    applySettings();
    QVERIFY(!kritaSettings().hasKey("textureSize"));
    setEnabled(LargeTextures, true);
    applySettings();
    QCOMPARE(kritaSettings().readEntry("textureSize", 0), 512);
}

void KisStudioTest::testShortDelayOverridesFrameRate()
{
    setEnabled(ShortDisplayDelay, true);
    applySettings();
    QCOMPARE(kritaSettings().readEntry("fpsLimit", 0), 240);
    setEnabled(ShortDisplayDelay, false);
    applySettings();
    QCOMPARE(kritaSettings().readEntry("fpsLimit", 0), 120);
    QVERIFY(!kritaSettings().hasKey("tabletEventsDelay"));
}

void KisStudioTest::testContentUrls_data()
{
    QTest::addColumn<QString>("url");
    QTest::addColumn<QString>("path");

    const QString storage = "content://com.android.externalstorage.documents/";
    const QString downloads = "content://com.android.providers.downloads.documents/";

    QTest::newRow("tablet storage") << storage + "document/primary%3AArt%2FMy%20cat.kra" << "/storage/emulated/0/Art/My cat.kra";
    QTest::newRow("not ASCII") << storage + "document/primary%3AK%C3%A4se.kra" << QString::fromUtf8("/storage/emulated/0/K\xc3\xa4se.kra");
    QTest::newRow("in a picked folder") << storage + "tree/primary%3AArt/document/primary%3AArt%2Fa.kra" << "/storage/emulated/0/Art/a.kra";
    QTest::newRow("memory card") << storage + "document/1A2B-3C4D%3Aa.kra" << "/storage/1A2B-3C4D/a.kra";
    QTest::newRow("download with path") << downloads + "document/raw%3A%2Fstorage%2Femulated%2F0%2FDownload%2Fa.png" << "/storage/emulated/0/Download/a.png";
    QTest::newRow("download with id") << downloads + "document/msf%3A1234" << QString();
    QTest::newRow("cloud") << "content://com.google.android.apps.docs.storage/document/acc%3D1%3Bdoc%3D2" << QString();
    QTest::newRow("leaves the folder") << storage + "document/primary%3A..%2F..%2Fdata%2Fa" << QString();
    QTest::newRow("strange volume") << storage + "document/..%2Fdata%3Aa" << QString();
    QTest::newRow("storage itself") << storage + "document/primary%3A" << QString();
    QTest::newRow("plain path") << "/storage/emulated/0/a.kra" << QString();
}

void KisStudioTest::testContentUrls()
{
    QFETCH(QString, url);
    QFETCH(QString, path);
    QCOMPARE(KisStudioStorage::pathFromContentUrl(url, "/storage/emulated/0"), path);
    // no all-files access here, so the address must come back unchanged
    QCOMPARE(KisStudioStorage::resolvePickedFile(url), url);
}

void KisStudioTest::testMeasurements()
{
    KisStudioPerf::resetReport();
    QVERIFY(KisStudioPerf::report().contains("Drawing one frame: no samples"));

    QThread *worker = QThread::create([]() {
        KisStudioPerf::JobTimer timer;
        QThread::msleep(20);
    });
    worker->start();
    worker->wait();
    delete worker;
    {
        KisStudioPerf::FrameTimer timer;
        QThread::msleep(5);
    }
    const QString report = KisStudioPerf::report();
    qDebug().noquote() << report;
    QVERIFY(report.contains(QRegularExpression("Drawing one frame: median [5-9]\\.")));
    QVERIFY(report.contains(QRegularExpression("Stroke calculation per frame: median [2-9][0-9]\\.")));
}

void KisStudioTest::testHeatLevels_data()
{
    using namespace KisStudioThermal;
    QTest::addColumn<int>("before");
    QTest::addColumn<int>("status");
    QTest::addColumn<float>("headroom");
    QTest::addColumn<int>("after");

    QTest::newRow("cool") << int(Normal) << 0 << 0.6f << int(Normal);
    QTest::newRow("getting warm") << int(Normal) << 0 << 0.86f << int(Warm);
    QTest::newRow("getting hot") << int(Warm) << 0 << 0.96f << int(Hot);
    QTest::newRow("straight to hot") << int(Normal) << 0 << 1.2f << int(Hot);
    QTest::newRow("still hot") << int(Hot) << 0 << 0.92f << int(Hot);
    QTest::newRow("hot to warm") << int(Hot) << 0 << 0.88f << int(Warm);
    QTest::newRow("still warm") << int(Warm) << 0 << 0.82f << int(Warm);
    QTest::newRow("cooled down") << int(Hot) << 0 << 0.7f << int(Normal);
    // tablets without a forecast
    QTest::newRow("status only, none") << int(Normal) << 0 << float(NAN) << int(Normal);
    QTest::newRow("status only, light") << int(Normal) << 1 << float(NAN) << int(Warm);
    QTest::newRow("status only, severe") << int(Normal) << 3 << float(NAN) << int(Hot);
    QTest::newRow("nothing known") << int(Hot) << -1 << float(NAN) << int(Normal);
}

void KisStudioTest::testHeatLevels()
{
    QFETCH(int, before);
    QFETCH(int, status);
    QFETCH(float, headroom);
    QFETCH(int, after);
    QCOMPARE(int(KisStudioThermal::nextLevel(KisStudioThermal::Level(before), status, headroom)), after);
}

SIMPLE_TEST_MAIN(KisStudioTest)
