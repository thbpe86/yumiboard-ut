#pragma once

#include <QTemporaryDir>
#include <QtGlobal>

// Points the keyboard at the source tree's bundled data and at throw-away
// config/data directories, so tests never touch the real user files.
struct TestEnvironment {
    QTemporaryDir config;
    QTemporaryDir data;
    TestEnvironment()
    {
        qputenv("YUMIBOARD_SHARE_DIR", YUMIBOARD_TEST_SHARE_DIR);
        qputenv("YUMIBOARD_CONFIG_DIR", config.path().toLocal8Bit());
        qputenv("YUMIBOARD_DATA_DIR", data.path().toLocal8Bit());
    }
};
