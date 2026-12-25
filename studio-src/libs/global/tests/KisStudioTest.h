/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KISSTUDIOTEST_H
#define KISSTUDIOTEST_H

#include <QObject>

class KisStudioTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void init();
    void testDefaultsAreWritten();
    void testUserValueWins();
    void testSwitchingOffRestoresStock();
    void testShortDelayOverridesFrameRate();
    void testContentUrls_data();
    void testContentUrls();
    void testMeasurements();
    void testHeatLevels_data();
    void testHeatLevels();
};

#endif // KISSTUDIOTEST_H
