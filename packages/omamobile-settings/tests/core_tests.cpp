// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Marsel Nenaj
#include "backend.h"
#include "deviceinfocontroller.h"
#include <QQuickItem>
#include <QQuickWindow>
#include <functional>
#include "actionrunner.h"
#include "appiconprovider.h"
#include "home_guard.h"
#include <QtTest>
#include <QQmlComponent>
#include <memory>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QTemporaryDir>

class CoreTests : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
        QCoreApplication::setApplicationVersion("0.1.0");
        QVERIFY(m_stubs.isValid());
        const QMap<QString, QByteArray> answers{{"on", R"({"available":true,"limit":90})"}, {"off", R"({"available":false})"}};
        for (auto it = answers.begin(); it != answers.end(); ++it) {
            QVERIFY(QDir(m_stubs.path()).mkpath(it.key()));
            QFile f(stubs(it.key()) + "/charge.sh");
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("printf '%s\\n' '" + it.value() + "'\n");
            QFile apps(stubs(it.key()) + "/apps.sh");
            QVERIFY(apps.open(QIODevice::WriteOnly));
            apps.write("case $1 in\n"
                       "  list) printf '%s\\n' '{\"apps\":[{\"id\":\"org.a.B\",\"name\":\"B\",\"icon\":\"b\"},{\"id\":\"c\",\"name\":\"C\",\"icon\":\"/c.png\"}],\"at\":1}' ;;\n"
                       "  cached) printf '%s\\n' '{\"apps\":null}' ;;\n"
                       "  info) printf '{\"id\":\"%s\",\"name\":\"B\",\"icon\":\"b\",\"path\":\"/x\",\"package\":\"bpkg\",\"version\":\"1-1\",\"size\":\"1.0 MiB\"}\\n' \"$2\" ;;\n"
                       "  *) printf '{\"args\":\"%s\"}\\n' \"$*\" ;;\n"
                       "esac\n");
            QFile a(stubs(it.key()) + "/accessibility.sh");
            QVERIFY(a.open(QIODevice::WriteOnly));
            a.write(it.key() == "on"
                ? "printf '%s\\n' '{\"text\":{\"available\":true,\"size\":14,\"sizes\":[12,14,16,18]},\"animations\":{\"available\":true,\"on\":false}}'\n"
                : "printf '%s\\n' '{\"text\":{\"available\":false},\"animations\":{\"available\":false}}'\n");
        }
        // The keyboard: one that can swipe and logs each call's arguments, and one that can't
        QFile k(stubs("on") + "/keyboard.sh");
        QVERIFY(k.open(QIODevice::WriteOnly));
        k.write("printf '%s\\n' \"$*\" >> \"$(dirname \"$0\")/keyboard-calls\"\n"
                "t=100; case \"$*\" in 'set tall 150') t=150 ;; esac\n"
                "case \"$*\" in 'set swipe off') s=false e= ;; 'set spelling american') s=true e=',\"error\":\"no\"' ;; *) s=true e= ;; esac\n"
                "printf '{\"available\":true,\"tall\":%s,\"wide\":100,\"swipes\":true,\"swipe\":%s,\"spelling\":\"british\",\"learns\":false%s}\\n' $t $s \"$e\"\n");
        QFile noSwipe(stubs("off") + "/keyboard.sh");
        QVERIFY(noSwipe.open(QIODevice::WriteOnly));
        noSwipe.write("printf '%s\\n' '{\"available\":false}'\n");
        // The vibration motor: one that takes every set but 30, logging each call's arguments, and none
        QFile v(stubs("on") + "/vibration.sh");
        QVERIFY(v.open(QIODevice::WriteOnly));
        v.write("printf '%s\\n' \"$*\" >> \"$(dirname \"$0\")/vibration-calls\"\n"
                "p=true; case \"$*\" in get) s=100 e= ;; 'set strength 30') s=60 e=',\"error\":\"no\"' ;; 'set plug off') s=0 p=false e= ;; *) s=$3 e= ;; esac\n"
                "printf '{\"available\":true,\"strength\":%s,\"plug\":%s%s}\\n' $s $p \"$e\"\n");
        QFile noMotor(stubs("off") + "/vibration.sh");
        QVERIFY(noMotor.open(QIODevice::WriteOnly));
        noMotor.write("printf '%s\\n' '{\"available\":false}'\n");
        // The equalizer: one that takes every set but Rock, logging each call's arguments, and none
        QFile eq(stubs("on") + "/equalizer.sh");
        QVERIFY(eq.open(QIODevice::WriteOnly));
        eq.write("printf '%s\\n' \"$*\" >> \"$(dirname \"$0\")/equalizer-calls\"\n"
                 "p=flat l=0,0,0,0,0,0,0 e=\n"
                 "case \"$*\" in 'set preset jazz') p=jazz l=0,0,0,-2,-3,0,0 ;; 'set preset rock') e=',\"error\":\"no\"' ;; 'set levels'*) p=custom l=0,0,0,-2,-3,0,4.5 ;; esac\n"
                 "printf '{\"available\":true,\"preset\":\"%s\",\"levels\":[%s],\"custom\":[0,0,0,0,0,0,0],\"presets\":[\"flat\",\"rock\",\"jazz\"]%s}\\n' $p $l \"$e\"\n");
        // Two outputs: the second takes, a third isn't there
        QFile au(stubs("on") + "/audio.sh");
        QVERIFY(au.open(QIODevice::WriteOnly));
        au.write("printf '%s\\n' \"$*\" >> \"$(dirname \"$0\")/audio-calls\"\n"
                 "a=true b=false e=\n"
                 "case \"$*\" in 'set output 99') a=false b=true ;; 'set output 7') e=',\"error\":\"gone\"' ;; esac\n"
                 "printf '{\"available\":true,\"outputs\":[{\"id\":\"79\",\"name\":\"Speakers\",\"on\":%s},{\"id\":\"99\",\"name\":\"Ears\",\"on\":%s}],\"inputs\":[]%s}\\n' $a $b \"$e\"\n");
        QFile noAu(stubs("off") + "/audio.sh");
        QVERIFY(noAu.open(QIODevice::WriteOnly));
        noAu.write("printf '%s\\n' '{\"available\":false}'\n");
        // Volumes: what was set last, slowly; and an output only
        QFile vol(stubs("on") + "/volume.sh");
        QVERIFY(vol.open(QIODevice::WriteOnly));
        vol.write("printf '%s\\n' \"$*\" >> \"$(dirname \"$0\")/volume-calls\"\n"
                  "m=68 r=40; case \"$1 $2\" in 'set media') m=$3 ;; 'set ring') r=$3 ;; esac; sleep 0.1\n"
                  "printf '{\"available\":true,\"media\":%s,\"ring\":%s,\"alarm\":90}\\n' $m $r\n");
        QFile oneVol(stubs("off") + "/volume.sh");
        QVERIFY(oneVol.open(QIODevice::WriteOnly));
        oneVol.write("printf '%s\\n' '{\"available\":true,\"media\":68}'\n");
        // Bluetooth quality: "mq" is refused
        QFile bt(stubs("on") + "/btquality.sh");
        QVERIFY(bt.open(QIODevice::WriteOnly));
        bt.write("case \"$*\" in 'set hq') q=hq ;; 'set mq') echo '{\"error\":\"no\"}'; exit 1 ;; *) q=auto ;; esac\n"
                 "printf '{\"available\":true,\"quality\":\"%s\"}\\n' $q\n");
        QFile noBt(stubs("off") + "/btquality.sh");
        QVERIFY(noBt.open(QIODevice::WriteOnly));
        noBt.write("printf '%s\\n' '{\"available\":false}'\n");
        // Two slots: the second takes but its modem is away for one read, a third is refused
        QFile sim(stubs("on") + "/sim.sh");
        QVERIFY(sim.open(QIODevice::WriteOnly));
        sim.write("d=$(dirname \"$0\"); echo \"$*\" >> $d/sim-calls; s() { printf '{\"available\":true,\"slots\":[{\"id\":\"1\",\"card\":\"Three\",\"on\":%s},{\"id\":\"2\",\"card\":\"\",\"on\":%s}]%s}\\n' $1 $2 \"$3\"; }\n"
                  "case \"$*\" in 'set 2') echo x > $d/sim-away; echo 2 > $d/sim-on; s false true ;; 'set 3') s false true ',\"error\":\"no such slot\"' ;;\n"
                  "get) if [ -e $d/sim-away ]; then rm $d/sim-away; echo '{\"available\":false}'; elif [ -e $d/sim-on ]; then s false true; else s true false; fi ;; esac\n");
        QFile noSim(stubs("off") + "/sim.sh");
        QVERIFY(noSim.open(QIODevice::WriteOnly));
        noSim.write("printf '%s\\n' '{\"available\":false}'\n");
        // A hotspot that keeps what stdin gives it; "off" fails
        QFile hot(stubs("on") + "/hotspot.sh");
        QVERIFY(hot.open(QIODevice::WriteOnly));
        hot.write("d=$(dirname \"$0\"); echo \"$*\" >> $d/hotspot-calls; e=\n"
                  "case $1 in set) cat > $d/hotspot-set ;; on) echo x > $d/hotspot-on ;; off) e=',\"error\":\"stuck\"' ;; esac\n"
                  "v='\"name\":\"Phone\",\"password\":\"12345678\"'; [ ! -e $d/hotspot-set ] || v=$(sed 's/^{//;s/}$//' $d/hotspot-set)\n"
                  "o=false; [ ! -e $d/hotspot-on ] || o=true\n"
                  "printf '{\"available\":true,\"on\":%s,%s,\"qr\":[\"11\",\"01\"]%s}\\n' $o \"$v\" \"$e\"\n");
        QFile noHot(stubs("off") + "/hotspot.sh");
        QVERIFY(noHot.open(QIODevice::WriteOnly));
        noHot.write("printf '%s\\n' '{\"available\":false}'\n");
        QFile noEq(stubs("off") + "/equalizer.sh");
        QVERIFY(noEq.open(QIODevice::WriteOnly));
        noEq.write("printf '%s\\n' '{\"available\":false}'\n");
        QFile display(stubs("on") + "/display.sh");
        QVERIFY(display.open(QIODevice::WriteOnly));
        display.write("printf '%s\\n' '{\"brightness\":50,\"refresh\":144,\"rates\":[30,48,50,60,90,120,144],\"doubletap\":true,\"auto\":true,\"light\":true,\"saver\":true,\"fit\":true}'\n");
        // "all": every section of the Accessibility page
        QVERIFY(QDir(m_stubs.path()).mkpath("all"));
        QFile all(stubs("all") + "/accessibility.sh");
        QVERIFY(all.open(QIODevice::WriteOnly));
        all.write("printf '%s\\n' '{\"text\":{\"available\":true,\"size\":14,\"sizes\":[12,14,16,18]},\"animations\":{\"available\":true,\"on\":false},\"longpress\":{\"available\":true,\"on\":true}}'\n");
        // a phone whose Bluetooth service crashed; `start` brings it back, except in "off", where it fails again
        for (const char *dir : {"on", "off"}) {
            QFile v(stubs(dir) + "/services.sh");
            QVERIFY(v.open(QIODevice::WriteOnly));
            const QByteArray down = R"({"id":"network","state":"ok","restarts":0,"fix":""},{"id":"bluetooth","state":"failed","restarts":0,"fix":"start"})";
            const QByteArray up = R"({"id":"network","state":"ok","restarts":0,"fix":""},{"id":"bluetooth","state":"ok","restarts":0,"fix":""})";
            v.write("case $1 in start) printf '%s\\n' '{\"services\":[" + (dir == QByteArray("on") ? up + "]}" : down + "],\"error\":\"it did not start\"}")
                    + "' ;; *) printf '%s\\n' '{\"services\":[" + down + "]}' ;; esac\n");
        }
        // "rec": a charger that starts with no limit, takes every set, and logs each call's arguments
        QVERIFY(QDir(m_stubs.path()).mkpath("rec"));
        QFile rec(stubs("rec") + "/charge.sh");
        QVERIFY(rec.open(QIODevice::WriteOnly));
        rec.write("printf '%s\\n' \"$*\" >> \"$(dirname \"$0\")/calls\"\n"
                  "case $1 in set) printf '{\"available\":true,\"limit\":%s}\\n' \"$3\" ;;\n"
                  "*) printf '{\"available\":true,\"limit\":100}\\n' ;; esac\n");
    }
    void probeShowsTheBatteryRowOnlyWhenTheBackendSaysAvailable() {
        Backend on;
        on.setBackendDir(stubs("on"));
        QCOMPARE(on.rows().size(), 5);
        QTRY_COMPARE(on.rows().size(), 11); // Battery, Keyboard, Vibration, Sound, SIM cards and Hotspot
        Backend off;
        off.setBackendDir(stubs("off"));
        off.setToolAvailable("charge", true);
        off.setToolAvailable("keyboard", true);
        off.setToolAvailable("vibration", true);
        off.setToolAvailable("equalizer", true);
        off.setToolAvailable("sim", true);
        off.setToolAvailable("hotspot", true);
        QTRY_COMPARE(off.rows().size(), 5); // the probe's answer clears it
    }
    void navigationRejectsUnknownAndHiddenActions() {
        Backend backend;
        backend.setBackendDir(stubs("off"));
        QVERIFY(backend.catalogProblems().isEmpty());
        QCOMPARE(backend.rows().size(), 5); // the Battery row waits for the charge backend, absent here
        backend.setToolAvailable("charge", true);
        QCOMPARE(backend.rows().size(), 6);
        backend.setToolAvailable("charge", false);
        QCOMPARE(backend.rows().size(), 5);
        QVERIFY(!backend.navigate("recording"));
        backend.activate("arbitrary-command");
        QCOMPARE(backend.page(), QString("root"));
        backend.activate("about");
        QCOMPARE(backend.page(), QString("about"));
        backend.activate("about");
        QCOMPARE(backend.page(), QString("about"));
        backend.back();
        QCOMPARE(backend.page(), QString("root"));
    }
    void displayPageGoesBackToRoot() {
        Backend backend;
        backend.setBackendDir(stubs("off"));
        QVERIFY(backend.navigate("display"));
        QCOMPARE(backend.page(), QString("display"));
        backend.back();
        QCOMPARE(backend.page(), QString("root"));
    }
    void batteryPageGoesBackToRoot() {
        Backend backend;
        backend.setBackendDir(stubs("off"));
        QVERIFY(backend.navigate("battery"));
        QCOMPARE(backend.page(), QString("battery"));
        backend.back();
        QCOMPARE(backend.page(), QString("root"));
        backend.search("charge limit");
        QCOMPARE(backend.rows().size(), 0); // hidden from search too while the backend reports no limit
        backend.setToolAvailable("charge", true);
        backend.search("charge limit");
        QCOMPARE(backend.rows().size(), 1);
        QCOMPARE(backend.rows().first().toMap()["id"].toString(), QString("battery"));
    }
    void appsPageGoesBackToRoot() {
        Backend backend;
        backend.setBackendDir(stubs("off"));
        QVERIFY(backend.navigate("apps"));
        QCOMPARE(backend.page(), QString("apps"));
        backend.back();
        QCOMPARE(backend.page(), QString("root"));
        backend.search("Installed apps");
        QCOMPARE(backend.rows().size(), 1);
        QCOMPARE(backend.rows().first().toMap()["id"].toString(), QString("apps"));
    }
    void runnerTakesAppIdsOnlyForApps() {
        ActionRunner runner;
        runner.setBackendDir(stubs("on"));
        QSignalSpy done(&runner, &ActionRunner::finished);
        const int ok = runner.run("apps", {"open", "org.a.B"});
        QStringList bad;
        for (const auto &id : {QString("../x"), QString("-x"), QString(".x"), QString("a/b"), QString("a..b"), QString("a b"), QString(129, QChar('a'))})
            bad << QString::number(runner.run("apps", {"open", id}));
        bad << QString::number(runner.run("apps", {"Org.a.B", "x"}));      // the verb stays a plain word
        bad << QString::number(runner.run("display", {"set", "org.a.B"})); // other tools keep the plain word
        const int tooMany = runner.run("apps", {"open", "a", "b"});
        QTRY_COMPARE(done.count(), bad.size() + 2);
        for (const auto &call : done) {
            const int id = call.at(2).toInt();
            if (id == ok) QCOMPARE(call.at(1).toMap().value("args").toString(), QString("open org.a.B"));
            else if (id == tooMany) QCOMPARE(call.at(1).toMap().value("error").toString(), QString("unknown action"));
            else { QVERIFY(bad.contains(QString::number(id))); QCOMPARE(call.at(1).toMap().value("error").toString(), QString("bad argument")); }
        }
    }
    void appsPageListsAndShowsOneApp() {
        ActionRunner runner;
        runner.setBackendDir(stubs("on"));
        Backend backend; // outlives the engine: the style singleton reads it until the engine goes
        backend.setBackendDir(stubs("off"));
        QQmlEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("actions", &runner);
        engine.addImageProvider(QStringLiteral("appicon"), new AppIconProvider);
        QQmlComponent component(&engine, QUrl("qrc:/AppsPage.qml"));
        std::unique_ptr<QObject> page(component.create());
        QVERIFY2(page, qPrintable(component.errorString()));
        // the page runs `apps cached` and `apps list` through the runner (the stub, not an installed backend)
        QTRY_VERIFY(!page->property("scanning").toBool());
        QVERIFY2(page->property("apps").toList().size() == 2, qPrintable(page->property("status").toString()));
        QCOMPARE(page->property("status").toString(), QString());
        QVERIFY(!page->property("canGoBack").toBool());
        QVariant icon;
        QMetaObject::invokeMethod(page.get(), "iconSource", Q_RETURN_ARG(QVariant, icon), Q_ARG(QVariant, QString("/opt/a b/x#1?.png")));
        QCOMPARE(icon.toString(), QString("file:///opt/a%20b/x%231%3F.png"));
        QMetaObject::invokeMethod(page.get(), "iconSource", Q_RETURN_ARG(QVariant, icon), Q_ARG(QVariant, QString("we#ird?n")));
        QCOMPARE(icon.toString(), QString("image://appicon/we%23ird%3Fn"));
        AppIconProvider provider;   // decodes the name: a theme lookup of "we#ird?n" (missing, so the fallback), never empty
        QSize got;
        QVERIFY(!provider.requestPixmap("we%23ird%3Fn", &got, QSize(24, 24)).isNull());
        QMetaObject::invokeMethod(page.get(), "showApp", Q_ARG(QVariant, page->property("apps").toList().at(0)));
        QVERIFY(page->property("canGoBack").toBool());
        QTRY_COMPARE(page->property("info").toMap().value("package").toString(), QString("bpkg"));
        QCOMPARE(page->property("info").toMap().value("id").toString(), QString("org.a.B"));
        QMetaObject::invokeMethod(page.get(), "goBack");
        QVERIFY(!page->property("canGoBack").toBool());
        // an ID the runner refuses is shown but not asked about, and a late answer for the app before it is dropped
        QMetaObject::invokeMethod(page.get(), "showApp", Q_ARG(QVariant, page->property("apps").toList().at(0)));
        const int late = page->property("infoReq").toInt();
        QVERIFY(late > 0);
        const QVariant odd = QVariantMap{{"id", "My App"}, {"name", "My App"}, {"icon", ""}, {"open", false}};
        QMetaObject::invokeMethod(page.get(), "showApp", Q_ARG(QVariant, odd));
        QVERIFY(!page->property("infoBusy").toBool());
        QVERIFY(page->property("infoStatus").toString().contains("Open it from the app drawer"));
        QCOMPARE(page->property("infoReq").toInt(), -1);
        QTest::qWait(300);   // the earlier info answer arrives now
        QCOMPARE(page->property("info").toMap().value("package").toString(), QString());
        QVERIFY(page->property("infoStatus").toString().contains("Open it from the app drawer"));
    }
    void backLeavesAnAppsDetailFirst() {
        Backend backend;
        backend.setBackendDir(stubs("off"));
        backend.setHomeCommand({});
        DeviceInfoController info(true);
        ActionRunner runner;
        runner.setBackendDir(stubs("on"));
        QQmlApplicationEngine engine;
        engine.addImageProvider(QStringLiteral("appicon"), new AppIconProvider);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("deviceInfo", &info);
        engine.rootContext()->setContextProperty("actions", &runner);
        engine.load(QUrl("qrc:/Main.qml"));
        QCOMPARE(engine.rootObjects().size(), 1);
        auto *window = engine.rootObjects().first();
        QVERIFY(backend.navigate("apps"));
        QObject *page = nullptr;
        QTRY_VERIFY((page = window->findChild<QObject *>("appsPage")) != nullptr);
        QTRY_COMPARE(page->property("apps").toList().size(), 2);
        QMetaObject::invokeMethod(page, "showApp", Q_ARG(QVariant, page->property("apps").toList().at(0)));
        QVERIFY(page->property("canGoBack").toBool());
        QVERIFY(QMetaObject::invokeMethod(window, "goBack"));   // the detail goes back to the list
        QCOMPARE(backend.page(), QString("apps"));
        QVERIFY(!page->property("canGoBack").toBool());
        QVERIFY(QMetaObject::invokeMethod(window, "goBack"));   // the list goes back to the root
        QCOMPARE(backend.page(), QString("root"));
    }
    void accessibilityPageGoesBackToRoot() {
        Backend backend;
        backend.setBackendDir(stubs("off"));
        QVERIFY(backend.navigate("accessibility"));
        QCOMPARE(backend.page(), QString("accessibility"));
        backend.back();
        QCOMPARE(backend.page(), QString("root"));
        backend.search("Accessibility");
        QCOMPARE(backend.rows().size(), 1);
        QCOMPARE(backend.rows().first().toMap()["id"].toString(), QString("accessibility"));
    }
    void accessibilityPageShowsTheBackendAnswer_data() {
        QTest::addColumn<QString>("stub");
        QTest::newRow("available") << "on";
        QTest::newRow("not available") << "off";
    }
    void accessibilityPageShowsTheBackendAnswer() {
        QFETCH(QString, stub);
        ActionRunner runner;
        runner.setBackendDir(stubs(stub));
        Backend backend; // outlives the engine: the style singleton reads it until the engine goes
        backend.setBackendDir(stubs(stub));
        QQmlEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("actions", &runner);
        QQmlComponent component(&engine, QUrl("qrc:/AccessibilityPage.qml"));
        std::unique_ptr<QObject> page(component.create());
        QVERIFY2(page, qPrintable(component.errorString()));
        // the page runs `accessibility get` through the runner (the stub, not an installed backend) and shows its answer
        QTRY_VERIFY(!page->property("busy").toBool());
        QCOMPARE(page->property("textAvailable").toBool(), stub == "on");
        QCOMPARE(page->property("animAvailable").toBool(), stub == "on");
        if (stub == "on") {
            QCOMPARE(page->property("textSize").toInt(), 14);
            QCOMPARE(page->property("anim").toString(), QString("off"));
        }
    }
    void keyboardPageShowsAndSetsSwipeTyping() {
        ActionRunner runner;
        runner.setBackendDir(stubs("on"));
        Backend backend; // outlives the engine, as above; its probe gets the other stub, so only the page's calls are logged
        backend.setBackendDir(stubs("off"));
        QQmlEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("actions", &runner);
        QQmlComponent component(&engine, QUrl("qrc:/KeyboardPage.qml"));
        QFile::remove(stubs("on") + "/keyboard-calls");
        std::unique_ptr<QObject> page(component.create());
        QVERIFY2(page, qPrintable(component.errorString()));
        QTRY_VERIFY(!page->property("busy").toBool());
        auto *swipe = page->findChild<QObject *>("swipeSwitch");
        auto *learns = page->findChild<QObject *>("learnsSwitch");
        QVERIFY(swipe && learns);
        QVERIFY(swipe->property("checked").toBool() && !learns->property("checked").toBool());
        QVERIFY(learns->property("enabled").toBool());
        QCOMPARE(page->property("spelling").toString(), QString("british"));
        QCOMPARE(page->property("status").toString(), QString());
        // off, and the two that hang on it can't be touched
        QVERIFY(QMetaObject::invokeMethod(page.get(), "set", Q_ARG(QVariant, "swipe"), Q_ARG(QVariant, "off")));
        QTRY_VERIFY(!page->property("busy").toBool());
        QVERIFY(!swipe->property("checked").toBool() && !learns->property("enabled").toBool());
        // a set that didn't take says so and keeps what was read back
        QVERIFY(QMetaObject::invokeMethod(page.get(), "set", Q_ARG(QVariant, "spelling"), Q_ARG(QVariant, "american")));
        QTRY_VERIFY(!page->property("busy").toBool());
        QCOMPARE(page->property("status").toString(), QString("no"));
        QCOMPARE(page->property("spelling").toString(), QString("british"));
        // the height: let go where it was sets nothing, else it snaps to a step
        auto *tall = page->findChild<QObject *>("tallSize");
        auto *slider = page->findChild<QObject *>("tallSlider");
        auto *shown = page->findChild<QObject *>("tallValue");
        QVERIFY(tall && slider && shown && page->findChild<QObject *>("wideSlider"));
        const auto commit = [tall](double v) { return QMetaObject::invokeMethod(tall, "commit", Q_ARG(QVariant, v)); };
        QCOMPARE(slider->property("value").toInt(), 100);
        QVERIFY(commit(102));
        QVERIFY(!page->property("busy").toBool());
        QVERIFY(commit(148));
        QTRY_VERIFY(!page->property("busy").toBool());
        QCOMPARE(slider->property("value").toInt(), 150);
        QCOMPARE(shown->property("text").toString(), QString(u"150\u00a0%"));
        QFile calls(stubs("on") + "/keyboard-calls");
        QVERIFY(calls.open(QIODevice::ReadOnly));
        QCOMPARE(calls.readAll(), QByteArray("get\nset swipe off\nset spelling american\nset tall 150\n"));
    }
    void keyboardPageSaysWhenItCannotChangeIt() {
        ActionRunner runner;
        runner.setBackendDir(stubs("off"));
        Backend backend;
        backend.setBackendDir(stubs("off"));
        QQmlEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("actions", &runner);
        QQmlComponent component(&engine, QUrl("qrc:/KeyboardPage.qml"));
        std::unique_ptr<QObject> page(component.create());
        QVERIFY2(page, qPrintable(component.errorString()));
        QTRY_VERIFY(!page->property("busy").toBool());
        QVERIFY(!page->property("available").toBool());
        QCOMPARE(page->property("status").toString(), QString("Settings cannot change this keyboard."));
    }
    void vibrationPageShowsAndSetsTheStrength() {
        ActionRunner runner;
        runner.setBackendDir(stubs("on"));
        Backend backend; // outlives the engine, as above; its probe gets the other stub, so only the page's calls are logged
        backend.setBackendDir(stubs("off"));
        QQmlEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("actions", &runner);
        QQmlComponent component(&engine, QUrl("qrc:/VibrationPage.qml"));
        QFile::remove(stubs("on") + "/vibration-calls");
        std::unique_ptr<QObject> page(component.create());
        QVERIFY2(page, qPrintable(component.errorString()));
        QTRY_VERIFY(!page->property("busy").toBool());
        auto *slider = page->findChild<QObject *>("vibrationSlider");
        auto *value = page->findChild<QObject *>("vibrationValue");
        QVERIFY(slider && value);
        QCOMPARE(slider->property("value").toInt(), 100);
        QCOMPARE(page->property("status").toString(), QString());
        const auto commit = [&page](double v) { return QMetaObject::invokeMethod(page.get(), "commit", Q_ARG(QVariant, v)); };
        QVERIFY(commit(100)); // let go where it was: nothing to set
        QVERIFY(!page->property("busy").toBool());
        QVERIFY(commit(58)); // snaps to a step
        QTRY_VERIFY(!page->property("busy").toBool());
        QCOMPARE(slider->property("value").toInt(), 60);
        QCOMPARE(value->property("text").toString(), QString(u"60\u00a0%"));
        // a set that didn't take says so, and the slider goes back to what the phone holds
        slider->setProperty("value", 30); // as a finger does, which breaks the binding
        QVERIFY(commit(30));
        QTRY_VERIFY(!page->property("busy").toBool());
        QCOMPARE(page->property("status").toString(), QString("no"));
        QCOMPARE(slider->property("value").toInt(), 60);
        QVERIFY(commit(0));
        QTRY_VERIFY(!page->property("busy").toBool());
        QCOMPARE(value->property("text").toString(), QString("Off"));
        auto *plug = page->findChild<QObject *>("vibrationPlug");
        QVERIFY(plug && plug->property("checked").toBool());
        plug->setProperty("checked", false);
        QVERIFY(QMetaObject::invokeMethod(plug, "toggled"));
        QTRY_VERIFY(!page->property("busy").toBool());
        QVERIFY(!plug->property("checked").toBool());
        QCOMPARE(page->property("plug").toString(), QString("off"));
        QFile calls(stubs("on") + "/vibration-calls");
        QVERIFY(calls.open(QIODevice::ReadOnly));
        QCOMPARE(calls.readAll(), QByteArray("get\nset strength 60\nset strength 30\nset strength 0\nset plug off\n"));
    }
    void vibrationPageSaysWhenThereIsNoMotor() {
        ActionRunner runner;
        runner.setBackendDir(stubs("off"));
        Backend backend;
        backend.setBackendDir(stubs("off"));
        QQmlEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("actions", &runner);
        QQmlComponent component(&engine, QUrl("qrc:/VibrationPage.qml"));
        std::unique_ptr<QObject> page(component.create());
        QVERIFY2(page, qPrintable(component.errorString()));
        QTRY_VERIFY(!page->property("busy").toBool());
        QVERIFY(!page->property("available").toBool());
        QCOMPARE(page->property("status").toString(), QString("Settings cannot set the vibration strength on this phone."));
    }
    void soundPageSetsPresetsAndLevels() {
        ActionRunner runner;
        runner.setBackendDir(stubs("on"));
        Backend backend; // outlives the engine; its probe gets the other stub, so only the page's calls are logged
        backend.setBackendDir(stubs("off"));
        QQmlEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("actions", &runner);
        QQmlComponent component(&engine, QUrl("qrc:/SoundPage.qml"));
        QFile::remove(stubs("on") + "/equalizer-calls");
        std::unique_ptr<QObject> page(component.create());
        QVERIFY2(page, qPrintable(component.errorString()));
        const auto idle = [&page] { return !page->property("busy").toBool(); };
        QTRY_VERIFY(idle());
        QCOMPARE(page->property("status").toString(), QString());
        const auto choose = [&page](const char *id) { return QMetaObject::invokeMethod(page.get(), "choose", Q_ARG(QVariant, QString(id))); };
        const auto commit = [&page](int band, double v) { return QMetaObject::invokeMethod(page.get(), "commit", Q_ARG(QVariant, band), Q_ARG(QVariant, v)); };
        QVERIFY(choose("jazz"));
        QTRY_VERIFY(idle());
        QCOMPARE(page->property("preset").toString(), QString("jazz"));
        QCOMPARE(page->property("levels").toList().at(4).toDouble(), -3.0);
        QVERIFY(commit(4, -3)); // let go where it was: nothing to set
        QVERIFY(idle());
        QVERIFY(commit(6, 4.6)); // snaps to half a dB, the other bands as they are
        QTRY_VERIFY(idle());
        QCOMPARE(page->property("preset").toString(), QString("custom"));
        QCOMPARE(page->property("levels").toList().at(6).toDouble(), 4.5);
        QVERIFY(choose("rock")); // a set that didn't take says so
        QTRY_VERIFY(idle());
        QCOMPARE(page->property("status").toString(), QString("no"));
        QCOMPARE(page->property("preset").toString(), QString("flat"));
        QFile calls(stubs("on") + "/equalizer-calls");
        QVERIFY(calls.open(QIODevice::ReadOnly));
        QCOMPARE(calls.readAll(), QByteArray("get\nset preset jazz\nset levels 20202016142029\nset preset rock\n"));
    }
    void soundPageChoosesTheOutput() {
        ActionRunner runner;
        runner.setBackendDir(stubs("on"));
        Backend backend;
        backend.setBackendDir(stubs("off"));
        QQmlEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("actions", &runner);
        QQmlComponent component(&engine, QUrl("qrc:/SoundPage.qml"));
        QFile::remove(stubs("on") + "/audio-calls");
        std::unique_ptr<QObject> page(component.create());
        QVERIFY2(page, qPrintable(component.errorString()));
        const auto idle = [&page] { return !page->property("deviceBusy").toBool(); };
        const auto on = [&page](int i) { return page->property("outputs").toList().at(i).toMap().value("on").toBool(); };
        const auto use = [&page](const char *id) { return QMetaObject::invokeMethod(page.get(), "use", Q_ARG(QVariant, QString("output")), Q_ARG(QVariant, QString(id))); };
        QTRY_VERIFY(idle());
        QCOMPARE(page->property("outputs").toList().size(), 2);
        QVERIFY(on(0));
        QVERIFY(use("99"));
        QTRY_VERIFY(idle());
        QVERIFY(on(1));
        QCOMPARE(page->property("deviceStatus").toString(), QString());
        QVERIFY(use("7")); // one that went meanwhile says so
        QTRY_VERIFY(idle());
        QCOMPARE(page->property("deviceStatus").toString(), QString("gone"));
        QFile calls(stubs("on") + "/audio-calls");
        QVERIFY(calls.open(QIODevice::ReadOnly));
        QVERIFY(calls.readAll().startsWith("get\nset output 99\nset output 7\n"));
    }
    void soundPageSetsTheVolumes() {
        ActionRunner runner;
        runner.setBackendDir(stubs("on"));
        Backend backend;
        backend.setBackendDir(stubs("off"));
        QQmlEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("actions", &runner);
        QQmlComponent component(&engine, QUrl("qrc:/SoundPage.qml"));
        QFile::remove(stubs("on") + "/volume-calls");
        std::unique_ptr<QObject> page(component.create());
        QVERIFY2(page, qPrintable(component.errorString()));
        const auto idle = [&page] { return !page->property("volumeBusy").toBool(); };
        const auto volume = [&page](const char *kind) { return page->property("volumes").toMap().value(kind).toInt(); };
        const auto set = [&page](const char *kind, double v, bool last) {
            return QMetaObject::invokeMethod(page.get(), "setVolume", Q_ARG(QVariant, QString(kind)), Q_ARG(QVariant, v), Q_ARG(QVariant, last));
        };
        QTRY_VERIFY(idle());
        QCOMPARE(volume("media"), 68);
        QCOMPARE(volume("alarm"), 90);
        QVERIFY(set("ring", 30.4, false)); // moving: the first goes out,
        QVERIFY(set("ring", 28, false));   // one on the way is skipped,
        QVERIFY(set("ring", 25, true));    // where it is let go is not
        QTRY_VERIFY(idle());
        QCOMPARE(volume("ring"), 25);
        QFile calls(stubs("on") + "/volume-calls");
        QVERIFY(calls.open(QIODevice::ReadOnly));
        QCOMPARE(calls.readAll(), QByteArray("get\nset ring 30\nset ring 25\n"));
        // without the script in WirePlumber: media only
        runner.setBackendDir(stubs("off"));
        std::unique_ptr<QObject> plain(component.create());
        QTRY_VERIFY(plain->property("volumesRead").toBool());
        QCOMPARE(plain->property("volumes").toMap().value("media").toInt(), 68);
        QVERIFY(!plain->property("volumes").toMap().contains("ring"));
    }
    void soundPageSetsTheBluetoothQuality() {
        ActionRunner runner;
        runner.setBackendDir(stubs("on"));
        Backend backend;
        backend.setBackendDir(stubs("off"));
        QQmlEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("actions", &runner);
        QQmlComponent component(&engine, QUrl("qrc:/SoundPage.qml"));
        std::unique_ptr<QObject> page(component.create());
        QVERIFY2(page, qPrintable(component.errorString()));
        const auto quality = [&page] { return page->property("btQuality").toString(); };
        QTRY_COMPARE(quality(), QString("auto"));
        QVERIFY(QMetaObject::invokeMethod(page.get(), "chooseBt", Q_ARG(QVariant, QString("hq"))));
        QTRY_COMPARE(quality(), QString("hq"));
        QVERIFY(QMetaObject::invokeMethod(page.get(), "chooseBt", Q_ARG(QVariant, QString("mq"))));
        QTRY_COMPARE(page->property("btStatus").toString(), QString("no"));
        QCOMPARE(quality(), QString("hq"));
        // without the setting in WirePlumber there is nothing to choose
        runner.setBackendDir(stubs("off"));
        std::unique_ptr<QObject> plain(component.create());
        QTRY_VERIFY(plain->property("volumesRead").toBool());
        QCOMPARE(plain->property("btQuality").toString(), QString());
    }
    void simPageWaitsForTheModem() {
        ActionRunner runner;
        runner.setBackendDir(stubs("on"));
        Backend backend;
        backend.setBackendDir(stubs("off"));
        QQmlEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("actions", &runner);
        QQmlComponent component(&engine, QUrl("qrc:/SimPage.qml"));
        for (const char *f : {"/sim-calls", "/sim-on", "/sim-away"}) QFile::remove(stubs("on") + f);
        std::unique_ptr<QObject> page(component.create());
        QVERIFY2(page, qPrintable(component.errorString()));
        const auto idle = [&page] { return !page->property("busy").toBool(); };
        const auto on = [&page](int i) { return page->property("slots").toList().at(i).toMap().value("on").toBool(); };
        const auto call = [&page](const char *id) { return QMetaObject::invokeMethod(page.get(), "use", Q_ARG(QVariant, QString(id))); };
        const auto refresh = [&page] { return QMetaObject::invokeMethod(page.get(), "refresh"); };
        QTRY_VERIFY(idle());
        QCOMPARE(page->property("status").toString(), QString());
        QVERIFY(on(0));
        QVERIFY(call("2"));
        QTRY_VERIFY(idle());
        QVERIFY(page->property("switching").toBool()); // taken, but the modem starts anew
        QVERIFY(refresh()); // and is away
        QTRY_VERIFY(idle());
        QVERIFY(page->property("switching").toBool());
        QVERIFY(on(1)); // the buttons stay
        QVERIFY(refresh());
        QTRY_VERIFY(idle());
        QVERIFY(!page->property("switching").toBool());
        QCOMPARE(page->property("status").toString(), QString());
        QVERIFY(call("3"));
        QTRY_VERIFY(idle());
        QVERIFY(!page->property("switching").toBool());
        QCOMPARE(page->property("status").toString(), QString("no such slot"));
        QFile calls(stubs("on") + "/sim-calls");
        QVERIFY(calls.open(QIODevice::ReadOnly));
        QVERIFY(calls.readAll().startsWith("get\nset 2\nget\n"));
    }
    void hotspotPageSavesAndHidesThePassword() {
        ActionRunner runner;
        runner.setBackendDir(stubs("on"));
        Backend backend;
        backend.setBackendDir(stubs("off"));
        QQmlEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("actions", &runner);
        QQmlComponent component(&engine, QUrl("qrc:/HotspotPage.qml"));
        for (const char *f : {"/hotspot-calls", "/hotspot-on", "/hotspot-set"}) QFile::remove(stubs("on") + f);
        std::unique_ptr<QObject> page(component.create());
        QVERIFY2(page, qPrintable(component.errorString()));
        const auto idle = [&page] { return !page->property("busy").toBool(); };
        const auto part = [&page](const char *name) { return page->findChild<QObject *>(name); };
        const auto click = [&part](const char *name) { return QMetaObject::invokeMethod(part(name), "clicked"); };
        QTRY_VERIFY(idle());
        QCOMPARE(page->property("status").toString(), QString());
        QCOMPARE(part("hotspotName")->property("text").toString(), QString("Phone"));
        QCOMPARE(part("hotspotPassword")->property("text").toString(), QString("12345678"));
        QCOMPARE(part("hotspotPassword")->property("echoMode").toInt(), 2); // TextInput.Password
        QVERIFY(!part("hotspotSave")->property("enabled").toBool()); // nothing changed
        QVERIFY(!page->property("showCode").toBool());
        QVERIFY(click("hotspotReveal"));
        QCOMPARE(part("hotspotPassword")->property("echoMode").toInt(), 0);
        QVERIFY(click("hotspotCode"));
        QVERIFY(page->property("showCode").toBool());
        part("hotspotPassword")->setProperty("text", "short");
        QVERIFY(!part("hotspotSave")->property("enabled").toBool());
        part("hotspotPassword")->setProperty("text", "a \"quoted\" one");
        QVERIFY(part("hotspotSave")->property("enabled").toBool());
        // switching it on meanwhile keeps what is being typed
        QVERIFY(QMetaObject::invokeMethod(page.get(), "ask", Q_ARG(QVariant, "on"), Q_ARG(QVariant, ""), Q_ARG(QVariant, "")));
        QTRY_VERIFY(idle());
        QVERIFY(part("hotspotSwitch")->property("checked").toBool());
        QCOMPARE(part("hotspotPassword")->property("text").toString(), QString("a \"quoted\" one"));
        QVERIFY(click("hotspotSave"));
        QTRY_VERIFY(idle());
        QVERIFY(!page->property("changed").toBool());
        QFile saved(stubs("on") + "/hotspot-set");
        QVERIFY(saved.open(QIODevice::ReadOnly));
        QCOMPARE(QJsonDocument::fromJson(saved.readAll()).object()["password"].toString(), QString("a \"quoted\" one"));
        // a refused switch goes back
        part("hotspotSwitch")->setProperty("checked", false);
        QVERIFY(QMetaObject::invokeMethod(page.get(), "ask", Q_ARG(QVariant, "off"), Q_ARG(QVariant, ""), Q_ARG(QVariant, "")));
        QTRY_VERIFY(idle());
        QVERIFY(part("hotspotSwitch")->property("checked").toBool());
        QCOMPARE(page->property("status").toString(), QString("stuck"));
    }
    void simPageWithBothSims() {
        ActionRunner runner;
        runner.setBackendDir(stubs("off")); // no SIM there: the answers are given by hand
        Backend backend;
        backend.setBackendDir(stubs("off"));
        QQmlEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("actions", &runner);
        QQmlComponent component(&engine, QUrl("qrc:/SimPage.qml"));
        std::unique_ptr<QObject> page(component.create());
        QVERIFY2(page, qPrintable(component.errorString()));
        QTRY_VERIFY(!page->property("busy").toBool());
        const auto apply = [&page](const char *card, const char *texts) {
            const QVariantMap one{{"id", "1"}, {"card", "Three"}, {"on", true}}, two{{"id", "2"}, {"card", card}, {"on", false}};
            QVariantMap r{{"available", true}, {"both", true}, {"slots", QVariantList{one, two}}};
            if (*texts) r["texts"] = texts;
            return QMetaObject::invokeMethod(page.get(), "apply", Q_ARG(QVariant, r));
        };
        QVERIFY(apply("", ""));
        QCOMPARE(page->property("cards").toInt(), 1);
        QVERIFY(page->property("both").toBool());
        QCOMPARE(page->property("texts").toString(), QString());
        QVERIFY(apply("giffgaff", "2"));
        QCOMPARE(page->property("cards").toInt(), 2);
        QCOMPARE(page->property("texts").toString(), QString("2"));
    }
    void soundPageSaysWhenThereIsNoEqualizer() {
        ActionRunner runner;
        runner.setBackendDir(stubs("off"));
        Backend backend;
        backend.setBackendDir(stubs("off"));
        QQmlEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("actions", &runner);
        QQmlComponent component(&engine, QUrl("qrc:/SoundPage.qml"));
        std::unique_ptr<QObject> page(component.create());
        QVERIFY2(page, qPrintable(component.errorString()));
        QTRY_VERIFY(!page->property("busy").toBool());
        QCOMPARE(page->property("status").toString(), QString("Settings cannot change the sound on this phone."));
    }
    // A page taller than the screen scrolls to its end: the last rows of Display were out of reach
    void tallPagesScroll() {
        ActionRunner runner;
        runner.setBackendDir(stubs("on"));
        Backend backend;
        backend.setBackendDir(stubs("on"));
        DeviceInfoController device;
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("actions", &runner);
        engine.rootContext()->setContextProperty("deviceInfo", &device);
        engine.load(QUrl("qrc:/Main.qml"));
        QCOMPARE(engine.rootObjects().size(), 1);
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        window->resize(360, 700);
        auto *view = window->findChild<QQuickItem *>("pageView");
        QVERIFY(view);
        for (const char *name : {"display", "sound", "sim", "hotspot", "keyboard", "battery", "accessibility", "vibration"}) {
            QVERIFY(backend.navigate(name));
            QTRY_VERIFY(view->property("contentHeight").toDouble() >= view->height() && view->height() > 100);
            if (qstrcmp(name, "display") == 0) {
                QTRY_VERIFY(view->property("contentHeight").toDouble() > view->height() + 100);
                QVERIFY(view->property("interactive").toBool());
                view->setProperty("contentY", 100);
            }
            //SHOT
            backend.back();
        }
        QCOMPARE(view->property("contentY").toDouble(), 0.0); // the next page starts at its top
        QVERIFY(backend.navigate("credits")); // scrolls by itself
        QTRY_COMPARE(view->property("contentHeight").toDouble(), view->height());
    }
    void accessibilityPageScrollsToItsLastButtons() {
        ActionRunner runner;
        runner.setBackendDir(stubs("all"));
        Backend backend; // outlives the engine: the style singleton reads it until the engine goes
        backend.setBackendDir(stubs("all"));
        QQmlEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("actions", &runner);
        QQmlComponent component(&engine, QUrl("qrc:/AccessibilityPage.qml"));
        QQuickWindow window;
        window.resize(900, 236); // about what a phone in landscape leaves for a page
        std::unique_ptr<QObject> object(component.create());
        auto *page = qobject_cast<QQuickItem *>(object.get());
        QVERIFY2(page, qPrintable(component.errorString()));
        page->setParentItem(window.contentItem());
        page->setSize(window.size());
        window.show();
        QTRY_VERIFY(page->property("lpAvailable").toBool());
        // the lower edge of the lowest button, in the page's coordinates
        std::function<qreal(QQuickItem *)> lowest = [&](QQuickItem *at) {
            qreal edge = at->isVisible() && at->property("visualState").isValid() ? at->mapRectToItem(page, at->boundingRect()).bottom() : 0;
            for (auto *child : at->childItems())
                edge = qMax(edge, lowest(child));
            return edge;
        };
        QTRY_VERIFY(lowest(page) > page->height()); // too high for the screen, or this shows nothing
        auto *flick = page->property("contentItem").value<QQuickItem *>();
        QVERIFY2(flick, "the page has nothing that scrolls");
        QTRY_VERIFY(flick->property("contentHeight").toReal() > page->height());
        flick->setProperty("contentY", flick->property("contentHeight").toReal() - page->height());
        QTRY_VERIFY(lowest(page) <= page->height());
        QCOMPARE(flick->property("contentWidth").toReal(), page->property("availableWidth").toReal());
        // a change that fails says so at the top: the page goes there; a failed refresh doesn't move it
        const auto answer = [&](bool set) {
            page->setProperty("setting", set);
            QMetaObject::invokeMethod(page, "apply", Q_ARG(QVariant, QVariant(QVariantMap{{"error", "no"}})));
            return flick->property("contentY").toReal();
        };
        QVERIFY(answer(false) > 0);
        QCOMPARE(answer(true), 0.0);
    }
    void servicesPageStartsACrashedService_data() {
        QTest::addColumn<QString>("stub");
        QTest::newRow("comes back") << "on";
        QTest::newRow("fails again") << "off";
    }
    void servicesPageStartsACrashedService() {
        QFETCH(QString, stub);
        ActionRunner runner;
        runner.setBackendDir(stubs(stub));
        Backend backend; // outlives the engine: the style singleton reads it until the engine goes
        backend.setBackendDir(stubs(stub));
        QQmlEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("actions", &runner);
        QQmlComponent component(&engine, QUrl("qrc:/ServicesPage.qml"));
        std::unique_ptr<QObject> page(component.create());
        QVERIFY2(page, qPrintable(component.errorString()));
        QTRY_VERIFY(!page->property("busy").toBool());
        QCOMPARE(page->property("status").toString(), QString("Needs attention: Bluetooth"));
        QVERIFY(QMetaObject::invokeMethod(page.get(), "start", Q_ARG(QVariant, QString("bluetooth"))));
        QCOMPARE(page->property("starting").toString(), QString("bluetooth"));
        QTRY_COMPARE(page->property("starting").toString(), QString());
        const QString after = stub == "on" ? "Everything that is on is running." : "Bluetooth: it did not start.";
        QCOMPARE(page->property("status").toString(), after);
        // a refresh keeps the error of a failed start on screen
        QVERIFY(QMetaObject::invokeMethod(page.get(), "refresh"));
        QTRY_VERIFY(!page->property("busy").toBool());
        QCOMPARE(page->property("status").toString(), stub == "on" ? QString("Needs attention: Bluetooth") : after);
    }
    void runnerKnowsChargeAndRejectsOthers() {
        ActionRunner runner;
        runner.setBackendDir(stubs("off"));
        QSignalSpy done(&runner, &ActionRunner::finished);
        const int bad = runner.run("nope", {"get"});
        const int badArg = runner.run("charge", {"set", "limit", "80;x"});
        const int charge = runner.run("charge", {"get"});
        QTRY_COMPARE(done.count(), 3);
        QMap<int, QString> errors;
        QMap<int, QVariantMap> answers;
        for (const auto &call : done) {
            errors[call.at(2).toInt()] = call.at(1).toMap()["error"].toString();
            answers[call.at(2).toInt()] = call.at(1).toMap();
        }
        QCOMPARE(errors[bad], QString("unknown action"));
        QCOMPARE(errors[badArg], QString("bad argument"));
        // the stub's own answer, so the runner ran the stub and not an installed charge.sh
        QCOMPARE(errors[charge], QString());
        QCOMPARE(answers[charge].value("available"), QVariant(false));
    }
    void batteryPageLoadsAndShowsTheBackendAnswer_data() {
        QTest::addColumn<QString>("stub");
        QTest::newRow("available") << "on";
        QTest::newRow("not available") << "off";
    }
    void batteryPageLoadsAndShowsTheBackendAnswer() {
        QFETCH(QString, stub);
        ActionRunner runner;
        runner.setBackendDir(stubs(stub));
        Backend backend; // outlives the engine: the style singleton reads it until the engine goes
        backend.setBackendDir(stubs(stub));
        QQmlEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("actions", &runner);
        QQmlComponent component(&engine, QUrl("qrc:/BatteryPage.qml"));
        std::unique_ptr<QObject> page(component.create());
        QVERIFY2(page, qPrintable(component.errorString()));
        QCOMPARE(page->property("minimum").toInt(), 50);
        QCOMPARE(page->property("maximum").toInt(), 100);
        QCOMPARE(page->property("step").toInt(), 5);
        // the page runs `charge get` through the runner and leaves "busy" with the stub's answer
        QTRY_VERIFY(!page->property("busy").toBool());
        if (stub == "on") {
            QVERIFY(page->property("available").toBool());
            QCOMPARE(page->property("limit").toInt(), 90);
            QVERIFY(page->property("limiting").toBool());
            QCOMPARE(page->property("chosen").toInt(), 90);
            QCOMPARE(page->property("status").toString(), QString("Charging stops at 90\u00a0% and starts again at 85\u00a0%."));
        } else {
            QVERIFY(!page->property("available").toBool());
            QCOMPARE(page->property("status").toString(), QString("Settings cannot set a charge limit on this phone."));
        }
        QMetaObject::invokeMethod(page.get(), "apply", QVariant(QVariantMap{{"available", true}, {"limit", 85}}));
        QVERIFY(page->property("available").toBool());
        QCOMPARE(page->property("limit").toInt(), 85);
        QCOMPARE(page->property("chosen").toInt(), 85);
        QCOMPARE(page->property("status").toString(), QString("Charging stops at 85\u00a0% and starts again at 80\u00a0%."));
        // 100 is no limit: the switch reads off, and the slider keeps the last limit
        QMetaObject::invokeMethod(page.get(), "apply", QVariant(QVariantMap{{"available", true}, {"limit", 100}}));
        QVERIFY(!page->property("limiting").toBool());
        QCOMPARE(page->property("chosen").toInt(), 85);
        QCOMPARE(page->property("status").toString(), QString("Off: the battery charges to 100\u00a0%."));
        QMetaObject::invokeMethod(page.get(), "apply", QVariant(QVariantMap{{"available", false}}));
        QCOMPARE(page->property("status").toString(), QString("Settings cannot set a charge limit on this phone."));
    }
    void batteryPageSwitchAndSliderSendTheLimit() {
        ActionRunner runner;
        runner.setBackendDir(stubs("rec"));
        Backend backend; // its own probe runs `charge get` too: give it the "off" stub, so only the page's calls are logged
        backend.setBackendDir(stubs("off"));
        QFile::remove(stubs("rec") + "/calls");
        QQmlEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("actions", &runner);
        QQmlComponent component(&engine, QUrl("qrc:/BatteryPage.qml"));
        std::unique_ptr<QObject> page(component.create());
        QVERIFY2(page, qPrintable(component.errorString()));
        QTRY_VERIFY(!page->property("busy").toBool());
        auto *toggle = page->findChild<QObject *>("chargeLimitSwitch");
        auto *slider = page->findChild<QObject *>("chargeLimitSlider");
        QVERIFY(toggle && slider);
        // no limit yet: the switch is off, the slider waits at 80 and can't be moved
        QCOMPARE(page->property("limit").toInt(), 100);
        QVERIFY(!toggle->property("checked").toBool());
        QVERIFY(!slider->property("enabled").toBool());
        QCOMPARE(slider->property("value").toInt(), 80);
        auto call = [&](const char *method, const QVariant &arg) {
            QVariant sent;
            QVERIFY(QMetaObject::invokeMethod(page.get(), method, Q_RETURN_ARG(QVariant, sent), Q_ARG(QVariant, arg)));
            QVERIFY2(sent.toBool(), method);
            QTRY_VERIFY(!page->property("busy").toBool());
        };
        // on: the slider's value; then the slider, snapped to a step; off: 100; on again: the last limit
        call("setEnabled", true);
        QCOMPARE(page->property("limit").toInt(), 80);
        QVERIFY(toggle->property("checked").toBool());
        QVERIFY(slider->property("enabled").toBool());
        call("commit", 54);
        QCOMPARE(page->property("limit").toInt(), 55);
        QCOMPARE(slider->property("value").toInt(), 55);
        call("setEnabled", false);
        QCOMPARE(page->property("limit").toInt(), 100);
        QVERIFY(!toggle->property("checked").toBool());
        QCOMPARE(slider->property("value").toInt(), 55);
        call("setEnabled", true);
        QCOMPARE(page->property("limit").toInt(), 55);
        // the slider below 50 stops at 50; at 100 it turns the limit off, and on again starts from 80
        call("commit", 20);
        QCOMPARE(page->property("limit").toInt(), 50);
        call("commit", 100);
        QVERIFY(!page->property("limiting").toBool());
        QVERIFY(!toggle->property("checked").toBool());
        call("setEnabled", true);
        QCOMPARE(page->property("limit").toInt(), 80);
        // the value the charger already holds starts nothing
        QVariant sent;
        QVERIFY(QMetaObject::invokeMethod(page.get(), "commit", Q_RETURN_ARG(QVariant, sent), Q_ARG(QVariant, 80)));
        QVERIFY(!sent.toBool());
        QFile calls(stubs("rec") + "/calls");
        QVERIFY(calls.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(calls.readAll()).split('\n', Qt::SkipEmptyParts),
                 QStringList({"get", "set limit 80", "set limit 55", "set limit 100", "set limit 55", "set limit 50",
                              "set limit 100", "set limit 80"}));
    }
    void searchHasOnlyImplementedRoutesAndBackClearsIt() {
        Backend backend;
        backend.setBackendDir(stubs("off"));
        backend.search("STORAGE");
        QCOMPARE(backend.rows().size(), 1);
        backend.search("brightness");
        QCOMPARE(backend.rows().size(), 1);
        QCOMPARE(backend.rows().first().toMap()["id"].toString(), QString("display"));
        QVERIFY(backend.searching());
        backend.back();
        QVERIFY(!backend.searching());
        backend.search("nonexistent preference");
        QVERIFY(backend.rows().isEmpty());
        backend.activate("about");
        QCOMPARE(backend.page(), QString("root"));
        backend.search("About");
        backend.activate("about");
        QCOMPARE(backend.page(), QString("about"));
        QVERIFY(!backend.searching());
        backend.search("credits");
        backend.activate("credits");
        QCOMPARE(backend.page(), QString("credits"));
        backend.search("disclaimer");
        backend.activate("disclaimer");
        QCOMPARE(backend.page(), QString("disclaimer"));
    }
    void backGoesUpOneLevelAndTheTopLevelGoesHome() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto marker = dir.filePath("home");
        const auto command = dir.filePath("omamobile-home");
        {
            QFile script(command);
            QVERIFY(script.open(QIODevice::WriteOnly));
            script.write("#!/bin/sh\necho home >>\"$1\"\n");
        }
        QVERIFY(QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        Backend backend;
        backend.setBackendDir(stubs("off"));
        backend.setHomeCommand({command, marker});
        QSignalSpy home(&backend, &Backend::homeRequested);
        // A page and a search on it: Back leaves the search, then the page.
        backend.activate("about");
        backend.search("storage");
        backend.back();
        QVERIFY(!backend.searching());
        QCOMPARE(backend.page(), QString("about"));
        backend.back();
        QCOMPARE(backend.page(), QString("root"));
        QCOMPARE(home.count(), 0);
        QVERIFY(!QFile::exists(marker));
        // The top level: the home screen, and Settings stays as it is.
        backend.back();
        QCOMPARE(home.count(), 1);
        QCOMPARE(backend.page(), QString("root"));
        QTRY_VERIFY(QFile::exists(marker));
        // A search at the top level is a level of its own.
        backend.search("about");
        backend.back();
        QVERIFY(!backend.searching());
        QCOMPARE(home.count(), 1);
        // Opened at the root again from outside (the launcher) with a page
        // open: the root is the top level, not a page with About behind it.
        backend.activate("about");
        QVERIFY(backend.Open("root"));
        backend.back();
        QCOMPARE(backend.page(), QString("root"));
        QCOMPARE(home.count(), 2);
        // Opened on a page: Back goes to the root first.
        QVERIFY(backend.Open("about"));
        backend.back();
        QCOMPARE(backend.page(), QString("root"));
        QCOMPARE(home.count(), 2);
        // No command (no shell): still no close and no error.
        backend.setHomeCommand({});
        backend.back();
        QCOMPARE(home.count(), 3);
    }
    void iconNamesCannotEscapeResources() {
        Backend backend;
        backend.setBackendDir(stubs("off"));
        QVERIFY(backend.icon("../catalog").isEmpty());
        QVERIFY(backend.icon("unknown").isEmpty());
        QVERIFY(backend.icon("system").startsWith("data:image/svg+xml;base64,"));
        // #9ece6a stands for the theme's colour; an icon in any other keeps that one in every theme
        const auto names = QDir(":/icons").entryList({"*.svg"});
        QVERIFY(!names.isEmpty());
        for (const auto &name : names) {
            QFile file(":/icons/" + name);
            QVERIFY(file.open(QIODevice::ReadOnly));
            QVERIFY2(!file.readAll().replace("#9ece6a", "").contains('#'), qPrintable(name));
        }
    }
    void atomicThemeReplacementIsObserved() {
        const auto directory = QDir::homePath() + "/.local/state/omarchy/current/theme";
        QVERIFY(QDir().mkpath(directory));
        const auto path = directory + "/colors.toml";
        auto save = [&path](const QByteArray &text) {
            QSaveFile file(path);
            return file.open(QIODevice::WriteOnly) && file.write(text) == text.size() && file.commit();
        };
        QVERIFY(save("background = '#112233'\nforeground = '#eeeeee'\naccent = '#66aa88'\n"));
        Backend backend;
        backend.setBackendDir(stubs("off"));
        QCOMPARE(backend.background(), QColor("#112233"));
        QVERIFY(save("background = '#ddeeff'\nforeground = '#112233'\naccent = '#557799'\n"));
        QTRY_COMPARE(backend.background(), QColor("#ddeeff"));
        QCOMPARE(backend.accent(), QColor("#557799"));
        QVERIFY(save("background = 'not-a-color'\n"));
        QTest::qWait(100);
        QCOMPARE(backend.background(), QColor("#ddeeff"));
    }
    void officialFontAndControlTokensObserveAtomicChanges() {
        const auto directory=QDir::homePath()+"/.local/state/omarchy/current/theme";
        QVERIFY(QDir().mkpath(directory));
        const auto save=[](const QString &path,const QByteArray &bytes) {
            QSaveFile file(path);
            return file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size() && file.commit();
        };
        QVERIFY(save(directory+"/colors.toml","background='#112233'\nforeground='#eeeeee'\naccent='#66aa88'\nmuted='#778899'\n"));
        QVERIFY(save(directory+"/shell.toml","[font]\nbase-size=12\n[controls]\nnormal-fill-alpha=0.04\n"));
        Backend backend;
        backend.setBackendDir(stubs("off"));
        QCOMPARE(backend.themeTokens()["fontScale"].toDouble(),1.0);
        QCOMPARE(backend.muted(),QColor("#778899"));
        const auto page=backend.page();
        QVERIFY(save(directory+"/shell.toml","[font]\nbase-size=18\nbody=19\n[controls]\nnormal-color='accent'\nnormal-fill-alpha=0.2\nfocus-border-width=2\n"));
        QTRY_COMPARE(backend.themeTokens()["fontScale"].toDouble(),1.5);
        QCOMPARE(backend.themeTokens()["font.body"].toInt(),19);
        QCOMPARE(backend.themeTokens()["focusBorderWidth"].toInt(),2);
        QCOMPARE(backend.page(),page);
    }
    void neutralPreviewAndUnknownValues() {
        DeviceInfoController info(true);
        QSignalSpy changed(&info, &DeviceInfoController::changed);
        info.refresh();
        QCOMPARE(changed.size(), 1);
        QVERIFY(!info.busy());
        QCOMPARE(info.info()["settingsVersion"].toString(), QString("0.1.0"));
        QCOMPARE(info.info()["model"].toString(), QString("Mobile device"));
        QVERIFY(info.info()["storageKnown"].toBool());
        QVERIFY(DeviceInfoController::formatBytes(0).isEmpty());
        QCOMPARE(DeviceInfoController::formatBytes(1000000000), QString("1.0 GB"));
        const QString machine = "PRETTY_HOSTNAME=x\nHARDWARE_VENDOR=\"Xiaomi\"\nHARDWARE_MODEL=Mi 10T Pro\n";
        QCOMPARE(DeviceInfoController::field(machine, "HARDWARE_VENDOR"), QString("Xiaomi"));
        QCOMPARE(DeviceInfoController::field(machine, "HARDWARE_MODEL"), QString("Mi 10T Pro"));
        QVERIFY(DeviceInfoController::field(machine, "HOSTNAME").isEmpty());
        QVERIFY(DeviceInfoController::field(QString(), "HARDWARE_VENDOR").isEmpty());
        for (const auto &key : {"serial", "imei", "hostname", "username", "address"})
            QVERIFY(!info.info().contains(key));
    }
    void actualWindowAndReadOnlyAbout() {
        Backend backend;
        backend.setBackendDir(stubs("off"));
        backend.setHomeCommand({});
        DeviceInfoController info(true);
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("deviceInfo", &info);
        engine.load(QUrl("qrc:/Main.qml"));
        QCOMPARE(engine.rootObjects().size(), 1);
        auto *window = engine.rootObjects().first();
        auto *search = window->findChild<QObject *>("settingsSearch");
        QVERIFY(search);
        search->setProperty("text", "Storage");
        backend.search("Storage");
        QVERIFY(QMetaObject::invokeMethod(window, "goBack"));
        QVERIFY(!backend.searching());
        QCOMPARE(search->property("text").toString(), QString());
        // Escape (the shell's Back) at the top level asks for the home screen
        // and leaves the window open; it used to close the app.
        QSignalSpy home(&backend, &Backend::homeRequested);
        QVERIFY(QMetaObject::invokeMethod(window, "goBack"));
        QCOMPARE(home.count(), 1);
        QVERIFY(window->property("visible").toBool());
        QVERIFY(backend.navigate("about"));
        QTRY_COMPARE(info.info()["model"].toString(), QString("Mobile device"));

    }
    void creditsFileFormat() {
        QString why;
        QCOMPARE(Backend::parseCredits(R"({"people":[{"login":"ab-1"},{"login":"C"}]})", &why).size(), 2);
        for (const char *bad : {"", "[]", R"({"people":[]})", R"({"people":[{"name":"A"}]})",
                R"({"people":[{"name":"A","login":"x"}]})", R"({"people":[{"login":"x","email":"a@b.c"}]})",
                R"({"people":[{"login":"bad login"}]})", R"({"people":[{"login":"x"},{"login":"X"}]})"}) {
            why.clear();
            QVERIFY2(Backend::parseCredits(bad, &why).isEmpty(), bad);
            QVERIFY2(!why.isEmpty(), bad);
        }
    }
    void bundledCreditsAndCreditsPage() {
        Backend backend;
        backend.setBackendDir(stubs("off"));
        backend.setHomeCommand({});
        const auto people = backend.credits();
        QVERIFY(people.size() > 5);
        for (const auto &p : people) {
            QVERIFY(!p.toMap()["login"].toString().isEmpty());
            QVERIFY(!p.toMap().contains("name"));
        }
        QVERIFY(backend.catalogProblems().isEmpty());
        QVERIFY(backend.navigate("about"));
        QVERIFY(backend.navigate("credits"));
        QCOMPARE(backend.title(), QString("Credits"));
        backend.back();
        QCOMPARE(backend.page(), QString("about"));
        QVERIFY(backend.navigate("disclaimer"));
        QCOMPARE(backend.title(), QString("Disclaimer"));
        backend.back();
        QCOMPARE(backend.page(), QString("about"));
        // The real window: the Credits page lists everyone, the About page has the row and the disclaimer.
        DeviceInfoController info(true);
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("deviceInfo", &info);
        engine.load(QUrl("qrc:/Main.qml"));
        QCOMPARE(engine.rootObjects().size(), 1);
        auto *window = engine.rootObjects().first();
        QTRY_VERIFY(window->findChild<QObject *>("creditsRow"));
        QVERIFY(window->findChild<QObject *>("disclaimer"));
        {
            // Two columns, in order, and the kernel alone across both.
            // Repeater delegates are visual children, not QObject children, so walk the item tree.
            std::function<QQuickItem *(QQuickItem *, const QString &)> find = [&](QQuickItem *at, const QString &name) -> QQuickItem * {
                if (at->objectName() == name) return at;
                for (auto *child : at->childItems()) if (auto *hit = find(child, name)) return hit;
                return nullptr;
            };
            auto *root = qobject_cast<QQuickWindow *>(window)->contentItem();
            const auto item = [&](const char *key) { return find(root, QString("fact-") + key); };
            QTRY_VERIFY(item("kernel") && item("kernel")->width() > 0);
            const char *keys[] = {"manufacturer", "memory", "architecture", "omarchyVersion", "shellVersion", "settingsVersion"};
            for (int i = 0; i < 6; ++i) {
                QVERIFY2(item(keys[i]), keys[i]);
                QCOMPARE(item(keys[i])->x() > 1, i % 2 == 1);
                if (i > 1) QVERIFY(item(keys[i])->y() > item(keys[i - 2])->y());
                if (i % 2) QCOMPARE(item(keys[i])->y(), item(keys[i - 1])->y());
            }
            QVERIFY(item("kernel")->x() < 1);
            QVERIFY(item("kernel")->y() > item("shellVersion")->y());
            QVERIFY(item("kernel")->width() > item("memory")->x() + item("memory")->width() - 2);
        }
        QVERIFY(backend.navigate("credits"));
        QTRY_VERIFY(window->findChild<QObject *>("creditsList"));
        QCOMPARE(window->findChild<QObject *>("creditsList")->property("count").toInt(), int(people.size()));
        QVERIFY(window->findChild<QObject *>("creditsList")->property("atYBeginning").toBool());
        {
            // The intro is whole and above the list, not clipped in the list's header.
            auto *intro = window->findChild<QQuickItem *>("creditsIntro");
            auto *list = window->findChild<QQuickItem *>("creditsList");
            QVERIFY(intro && list);
            QTRY_VERIFY(intro->height() > 0 && list->height() > 0);
            QVERIFY(intro->y() >= 0);
            QCOMPARE(intro->parentItem(), list->parentItem());
            QVERIFY(list->y() >= intro->y() + intro->height());
            QCOMPARE(intro->height(), intro->implicitHeight());
            QVERIFY(intro->property("lineCount").toInt() > 1);
        }
        QVERIFY(QMetaObject::invokeMethod(window, "goBack"));
        QCOMPARE(backend.page(), QString("about"));
        QTRY_VERIFY(window->findChild<QObject *>("creditsRow"));
        QVERIFY(!window->findChild<QObject *>("creditsList") || !window->findChild<QObject *>("creditsList")->property("visible").toBool());
        // The About row opens the Disclaimer page; its four sections keep the sourced wording.
        QVERIFY(QMetaObject::invokeMethod(window->findChild<QObject *>("disclaimer"), "clicked"));
        QCOMPARE(backend.page(), QString("disclaimer"));
        QTRY_VERIFY(window->findChild<QObject *>("disclaimerPage"));
        {
            std::function<QString(QQuickItem *)> text = [&](QQuickItem *at) {
                QString all = at->property("text").toString() + "\n";
                for (auto *child : at->childItems()) all += text(child);
                return all;
            };
            std::function<int(QQuickItem *)> sections = [&](QQuickItem *at) {
                int n = at->objectName().startsWith("disclaimer-") ? 1 : 0;
                for (auto *child : at->childItems()) n += sections(child);
                return n;
            };
            auto *root = qobject_cast<QQuickWindow *>(window)->contentItem();
            QTRY_COMPARE(sections(root), 4);
            const QString all = text(root);
            QVERIFY(all.contains("It isn't an official Omarchy or Basecamp product."));
            QVERIFY(all.contains("On the Pixel 7 Pro the installer writes only slot B"));
            QVERIFY(all.contains("without warranty of any kind"));
        }
        QVERIFY(QMetaObject::invokeMethod(window, "goBack"));
        QCOMPARE(backend.page(), QString("about"));
    }
private:
    // Stand-ins for backends/charge.sh, backends/accessibility.sh and backends/apps.sh, so no test reads a backend
    // installed on the host: "on" answers like a phone with a declared charge limit and both Omarchy accessibility
    // commands, "off" like one with neither; both answer the same two apps.
    QString stubs(const QString &name) const { return m_stubs.filePath(name); }
    QTemporaryDir m_stubs;
};
QTEST_MAIN(CoreTests)
#include "core_tests.moc"
