/*
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */
#include <BreezeIcons>
#include <QDir>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFile>
#include <QFontDatabase>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMimeData>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickView>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <paneleditor.h>
#include <volumecontroller.h>

class ButtonTestAudio : public SystemVolume::AudioSystem
{
public:
    QList<SystemVolume::Sink> read(QString *error) override
    {
        error->clear();
        return {};
    }
    QString setVolume(const QString &, int) override
    {
        return QStringLiteral("unavailable");
    }
    QString setMuted(const QString &, bool) override
    {
        return QStringLiteral("unavailable");
    }
    QString setDefault(const QString &) override
    {
        return QStringLiteral("unavailable");
    }
};

class PanelButtonUiTest : public QObject
{
    Q_OBJECT
    std::unique_ptr<QTemporaryDir> directory;
    std::unique_ptr<ControlPanel::PanelEditor> editor;
    std::unique_ptr<SystemVolume::VolumeController> volume;
    std::unique_ptr<QQuickView> view;
    QObject *dialog = nullptr;
    QString documentPath;
    QString folderPath;

    static QQuickItem *visualFind(QQuickItem *item, const QString &name)
    {
        if (item->objectName() == name)
            return item;
        for (auto *child : item->childItems())
            if (auto *found = visualFind(child, name))
                return found;
        return nullptr;
    }
    QQuickItem *find(const QString &name) const
    {
        if (auto *item = visualFind(view->contentItem(), name))
            return item;
        return view->rootObject()->findChild<QQuickItem *>(name);
    }
    bool set(const QString &name, const char *property, const QVariant &value)
    {
        auto *item = find(name);
        return item && item->setProperty(property, value);
    }
    bool click(const QString &name)
    {
        view->grabWindow();
        auto *item = find(name);
        if (!item || !item->isVisible() || !item->isEnabled())
            return false;
        const auto point = item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint();
        if (!QRect(QPoint(), view->size()).contains(point))
            return false;
        QTest::mouseClick(view.get(), Qt::LeftButton, Qt::NoModifier, point);
        QCoreApplication::processEvents();
        return true;
    }
    QVariantMap button(int index = 0) const
    {
        return editor->currentPage().value(QStringLiteral("slots")).toList()[index].toMap();
    }
    QVariantMap website(const QString &name) const
    {
        return {{QStringLiteral("kind"), QStringLiteral("website")},
                {QStringLiteral("name"), name},
                {QStringLiteral("target"), QVariantMap{{QStringLiteral("url"), QStringLiteral("https://example.com")}}}};
    }
    bool saveEvidence(const QString &name)
    {
        const auto output = qEnvironmentVariable("KDECONNECT_PANEL_BUTTON_EVIDENCE_DIR");
        if (output.isEmpty())
            return true;
        return QDir().mkpath(output) && view->grabWindow().save(QDir(output).filePath(name + QStringLiteral(".png")));
    }
    Qt::DropAction drop(int index, const QMimeData &data, Qt::DropActions actions)
    {
        auto *slot = find(QStringLiteral("panelSlot-%1").arg(index));
        if (!slot)
            return Qt::IgnoreAction;
        const auto point = slot->mapToScene(QPointF(slot->width() / 2, slot->height() / 2)).toPoint();
        QDragEnterEvent enter(point, actions, &data, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(view.get(), &enter);
        QDragMoveEvent move(point, actions, &data, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(view.get(), &move);
        QDropEvent event(point, actions, &data, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(view.get(), &event);
        return event.isAccepted() ? event.dropAction() : Qt::IgnoreAction;
    }
private Q_SLOTS:
    void initTestCase()
    {
        QQuickStyle::setStyle(QStringLiteral("Basic"));
        BreezeIcons::initIcons();
        QIcon::setThemeName(QStringLiteral("breeze"));
#ifdef Q_OS_WIN
        QVERIFY(QFontDatabase::addApplicationFont(QStringLiteral("C:/Windows/Fonts/msyh.ttc")) >= 0);
        QFont font(QStringLiteral("Microsoft YaHei UI"));
        font.setPixelSize(14);
        QGuiApplication::setFont(font);
#endif
    }
    void init()
    {
        QTest::failOnWarning();
        directory = std::make_unique<QTemporaryDir>();
        QVERIFY(directory->isValid());
        documentPath = QDir(directory->path()).filePath(QStringLiteral("测试 document.txt"));
        folderPath = QDir(directory->path()).filePath(QStringLiteral("folder.with.dots"));
        QVERIFY(QDir().mkpath(folderPath));
        QFile file(documentPath);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write("owned fixture\n"), 14);
        file.close();
        editor = std::make_unique<ControlPanel::PanelEditor>(QDir(directory->path()).filePath(QStringLiteral("config")));
        volume = std::make_unique<SystemVolume::VolumeController>(nullptr, std::make_unique<ButtonTestAudio>(), false);
        view = std::make_unique<QQuickView>();
        view->setColor(QColor(QStringLiteral("#f5f7fb")));
        view->engine()->rootContext()->setContextProperty(QStringLiteral("panelEditor"), editor.get());
        view->engine()->rootContext()->setContextProperty(QStringLiteral("localVolume"), volume.get());
        view->setResizeMode(QQuickView::SizeRootObjectToView);
        view->setSource(QUrl::fromLocalFile(QFINDTESTDATA("../app/qml/ControlDashboard.qml")));
        QCOMPARE(view->status(), QQuickView::Ready);
        view->resize(1240, 800);
        view->show();
        QVERIFY(QTest::qWaitForWindowExposed(view.get()));
        dialog = view->rootObject()->findChild<QObject *>(QStringLiteral("panelButtonDialog"));
        QVERIFY(dialog);
    }
    void cleanup()
    {
        // Close test-owned popups before destroying their native parent window.
        for (auto *window : QGuiApplication::topLevelWindows()) {
            if (window != view.get() && window->inherits("QQuickPopupWindow"))
                window->close();
        }
        QCoreApplication::processEvents();
        if (view)
            view->setSource(QUrl());
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        view.reset();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        volume.reset();
        editor.reset();
        QCoreApplication::processEvents();
        directory.reset();
    }
    void allKindsSaveFromProductionForm_data()
    {
        QTest::addColumn<int>("type");
        QTest::addColumn<QString>("kind");
        QTest::newRow("program") << 0 << QStringLiteral("program");
        QTest::newRow("website") << 1 << QStringLiteral("website");
        QTest::newRow("file") << 2 << QStringLiteral("file");
        QTest::newRow("folder") << 3 << QStringLiteral("folder");
        QTest::newRow("shortcut") << 4 << QStringLiteral("shortcut");
        QTest::newRow("system") << 5 << QStringLiteral("system");
        QTest::newRow("command") << 6 << QStringLiteral("command");
    }
    void referenceNavigationAndDialogsStayReachable_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::newRow("normal") << QSize(1240, 800);
        QTest::newRow("minimum") << QSize(980, 640);
    }
    void referenceNavigationAndDialogsStayReachable()
    {
        QFETCH(QSize, size);
        view->resize(size);
        const auto suffix = QStringLiteral("-%1x%2").arg(size.width()).arg(size.height());
        const auto insideWindow = [&](QQuickItem *item) {
            if (!item || !item->isVisible() || item->width() <= 0 || item->height() <= 0)
                return false;
            const auto bounds = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
            return QRectF(QPointF(), QSizeF(size)).adjusted(-1, -1, 1, 1).contains(bounds);
        };
        const auto popupInsideWindow = [&](QObject *popup) {
            return popup && insideWindow(popup->property("background").value<QQuickItem *>());
        };
        QSignalSpy connections(view->rootObject(), SIGNAL(openConnections()));
        QVERIFY(connections.isValid());
        for (int section = 0; section < 6; ++section) {
            auto *navigation = find(QStringLiteral("panelNavigation-%1").arg(section));
            QVERIFY(insideWindow(navigation));
            QVERIFY(click(navigation->objectName()));
            QTRY_COMPARE(view->rootObject()->property("section").toInt(), section);
            QVERIFY(saveEvidence(QStringLiteral("navigation-%1").arg(section) + suffix));
            if (section == 0) {
                for (const auto &dial : {"digital", "analog", "weather", "info", "car", "hass", "sysinfo"}) {
                    QVERIFY(editor->setIdle(QStringLiteral("dialId"), QString::fromLatin1(dial)));
                    auto *current = find(QStringLiteral("panelDialCurrent"));
                    QTRY_COMPARE(current->property("dialId").toString(), QString::fromLatin1(dial));
                    QVERIFY(insideWindow(current));
                    QVERIFY(saveEvidence(QStringLiteral("gallery-%1").arg(QString::fromLatin1(dial)) + suffix));
                }
                const auto before = editor->config();
                QVERIFY(click(QStringLiteral("panelDialSettingsGear")));
                auto *settings = view->rootObject()->findChild<QObject *>(QStringLiteral("panelDialSettings"));
                QVERIFY(settings);
                QTRY_VERIFY(settings->property("visible").toBool());
                QVERIFY(popupInsideWindow(settings));
                QVERIFY(saveEvidence(QStringLiteral("dial-settings") + suffix));
                QVERIFY(click(QStringLiteral("panelDialSettingsCancel")));
                QCOMPARE(editor->config(), before);
                QVERIFY(click(QStringLiteral("panelDialFeatured")));
                auto *confirmation = view->rootObject()->findChild<QObject *>(QStringLiteral("panelDialConfirmation"));
                QVERIFY(confirmation);
                QTRY_VERIFY(confirmation->property("visible").toBool());
                QVERIFY(popupInsideWindow(confirmation));
                QVERIFY(saveEvidence(QStringLiteral("dial-confirmation") + suffix));
                QVERIFY(click(QStringLiteral("panelDialSelectCancel")));
                QCOMPARE(editor->config(), before);
            } else if (section == 1) {
                auto *phone = find(QStringLiteral("panelPhonePreview"));
                QVERIFY(insideWindow(phone));
                QVERIFY(qAbs(phone->width() / phone->height() - 2.1) < 0.01);
                for (int index = 0; index < 18; ++index)
                    QVERIFY(insideWindow(find(QStringLiteral("panelSlot-%1").arg(index))));
                QVERIFY(click(QStringLiteral("panelSlot-0")));
                QTRY_VERIFY(dialog->property("visible").toBool());
                QVERIFY(popupInsideWindow(dialog));
                QVERIFY(saveEvidence(QStringLiteral("button-form") + suffix));
                QVERIFY(click(QStringLiteral("panelButtonCancel")));
            } else if (section == 2) {
                QVERIFY(insideWindow(find(QStringLiteral("panelOpenConnections"))));
                QVERIFY(click(QStringLiteral("panelOpenConnections")));
                QCOMPARE(connections.count(), 1);
            } else if (section == 3 || section == 4) {
                const QString prefix = section == 3 ? QStringLiteral("panelHass") : QStringLiteral("panelSysInfo");
                const auto before = editor->config();
                QVERIFY(insideWindow(find(prefix + QStringLiteral("ConfigureButton"))));
                QVERIFY(click(prefix + QStringLiteral("ConfigureButton")));
                auto *settings = view->rootObject()->findChild<QObject *>(prefix + QStringLiteral("Dialog"));
                QVERIFY(settings);
                QTRY_VERIFY(settings->property("visible").toBool());
                QVERIFY(popupInsideWindow(settings));
                QVERIFY(saveEvidence(prefix + QStringLiteral("-settings") + suffix));
                QVERIFY(click(prefix + QStringLiteral("Cancel")));
                QTRY_VERIFY(!settings->property("visible").toBool());
                QCOMPARE(editor->config(), before);
            } else {
                QVERIFY(insideWindow(find(QStringLiteral("panelOriginalFeatures"))));
                QVERIFY(click(QStringLiteral("panelOriginalFeatures")));
                QCOMPARE(connections.count(), 2);
            }
        }
    }
    void themedDefaultsAreAssetsAndBackfillPreservesCustomIcons()
    {
        const auto system = [](const QString &action) {
            return QVariantMap{{QStringLiteral("kind"), QStringLiteral("system")},
                               {QStringLiteral("name"), action},
                               {QStringLiteral("target"), QVariantMap{{QStringLiteral("action"), action}}}};
        };
        QVERIFY(editor->setButton(0, system(QStringLiteral("thisPc"))));
        QVERIFY(editor->setButton(1, system(QStringLiteral("recycleBin"))));
        const auto computerIcon = button(0).value(QStringLiteral("icon")).toString();
        const auto trashIcon = button(1).value(QStringLiteral("icon")).toString();
        QVERIFY(ControlPanel::PanelAssets::validId(computerIcon));
        QVERIFY(ControlPanel::PanelAssets::validId(trashIcon));
        QVERIFY(computerIcon != trashIcon);
        ControlPanel::PanelAssets assets(QDir(directory->path()).filePath(QStringLiteral("config")));
        const auto bytes = assets.read(trashIcon);
        QVERIFY(bytes);
        QCOMPARE(QImage::fromData(*bytes, "PNG").size(), QSize(256, 256));
        const auto document = ControlPanel::PanelDocument::fromJson(QJsonDocument(QJsonObject::fromVariantMap(editor->config())).toJson());
        QVERIFY(document);
        const auto projected =
            document->publicConfig().value(QStringLiteral("pages")).toArray()[0].toObject().value(QStringLiteral("slots")).toArray()[1].toObject();
        QCOMPARE(projected.value(QStringLiteral("icon")).toString(), trashIcon);
        QVERIFY(!projected.contains(QStringLiteral("target")));
        QImage custom(64, 64, QImage::Format_ARGB32);
        custom.fill(Qt::blue);
        const auto customPath = QDir(directory->path()).filePath(QStringLiteral("custom-default-test.png"));
        QVERIFY(custom.save(customPath));
        const auto customId = editor->importIcon(QUrl::fromLocalFile(customPath));
        auto customButton = website(QStringLiteral("Custom"));
        customButton.insert(QStringLiteral("icon"), customId);
        QVERIFY(editor->setButton(0, customButton));
        auto legacy = QJsonObject::fromVariantMap(editor->config());
        auto pages = legacy.value(QStringLiteral("pages")).toArray();
        auto page = pages[0].toObject();
        auto buttons = page.value(QStringLiteral("slots")).toArray();
        auto oldButton = buttons[1].toObject();
        oldButton.insert(QStringLiteral("icon"), QString());
        buttons[1] = oldButton;
        page.insert(QStringLiteral("slots"), buttons);
        pages[0] = page;
        legacy.insert(QStringLiteral("pages"), pages);
        ControlPanel::PanelStore external(QDir(directory->path()).filePath(QStringLiteral("config")));
        QVERIFY(external.load());
        QVERIFY(external.save(legacy, external.document().revision()));
        QTRY_COMPARE(editor->config().value(QStringLiteral("revision")).toLongLong(), external.document().revision());
        QCOMPARE(button(1).value(QStringLiteral("icon")).toString(), QString());
        const auto revision = editor->config().value(QStringLiteral("revision")).toLongLong();
        QVERIFY(click(QStringLiteral("panelFillMissingIcons")));
        QCOMPARE(editor->config().value(QStringLiteral("revision")).toLongLong(), revision + 1);
        QCOMPARE(button(0).value(QStringLiteral("icon")).toString(), customId);
        QCOMPARE(button(1).value(QStringLiteral("icon")).toString(), trashIcon);
        QVERIFY(button(2).isEmpty());
        const auto filled = editor->config();
        QVERIFY(click(QStringLiteral("panelFillMissingIcons")));
        QCOMPARE(editor->config(), filled);
    }
    void allKindsSaveFromProductionForm()
    {
        QFETCH(int, type);
        QFETCH(QString, kind);
        QVERIFY(click(QStringLiteral("panelSlot-0")));
        QTRY_VERIFY(dialog->property("visible").toBool());
        QVERIFY(set(QStringLiteral("panelButtonType"), "currentIndex", type));
        QString target;
        if (type == 0)
            target = QLatin1Char('"') + QCoreApplication::applicationFilePath() + QLatin1Char('"');
        if (type == 1)
            target = QStringLiteral("example.com/path?q=1#part");
        if (type == 2)
            target = documentPath;
        if (type == 3)
            target = folderPath;
        if (type == 6)
            target = QStringLiteral("test-command-key");
        QVERIFY(set(QStringLiteral("panelButtonTarget"), "text", target));
        if (type == 4) {
            QVERIFY(set(QStringLiteral("panelShortcutCtrl"), "checked", true));
            QVERIFY(set(QStringLiteral("panelShortcutShift"), "checked", true));
        }
        if (type == 5)
            QVERIFY(set(QStringLiteral("panelButtonSystem"), "currentIndex", 4));
        QVERIFY(click(QStringLiteral("panelButtonSave")));
        QTRY_VERIFY(!dialog->property("visible").toBool());
        const auto saved = button();
        QCOMPARE(saved.value(QStringLiteral("kind")).toString(), kind);
        QVERIFY(!saved.value(QStringLiteral("id")).toString().isEmpty());
        QVERIFY(!saved.value(QStringLiteral("name")).toString().isEmpty());
        const auto value = saved.value(QStringLiteral("target")).toMap();
        if (type == 0)
            QCOMPARE(value.value(QStringLiteral("path")).toString(), QCoreApplication::applicationFilePath());
        if (type == 1) {
            QCOMPARE(value.value(QStringLiteral("url")).toString(), QStringLiteral("https://example.com/path?q=1#part"));
            QCOMPARE(saved.value(QStringLiteral("name")).toString(), QStringLiteral("example.com"));
        }
        if (type == 2)
            QCOMPARE(value.value(QStringLiteral("path")).toString(), documentPath);
        if (type == 3)
            QCOMPARE(saved.value(QStringLiteral("name")).toString(), QStringLiteral("folder.with.dots"));
        if (type == 4) {
            const auto keys = value.value(QStringLiteral("keys")).toStringList();
            QCOMPARE(keys.size(), 3);
            QCOMPARE(keys.mid(0, 2), QStringList({QStringLiteral("CTRL"), QStringLiteral("SHIFT")}));
        }
        if (type == 5)
            QCOMPARE(value.value(QStringLiteral("action")).toString(), QStringLiteral("showDesktop"));
        if (type == 6)
            QCOMPARE(value.value(QStringLiteral("key")).toString(), target);
        ControlPanel::PanelEditor restored(QDir(directory->path()).filePath(QStringLiteral("config")));
        QCOMPARE(restored.config(), editor->config());
    }
    void programRenameRetainsArgumentsAndDirectoryAndValidatesInline()
    {
        const QVariantMap target{{QStringLiteral("path"), QCoreApplication::applicationFilePath()},
                                 {QStringLiteral("arguments"), QVariantList{QStringLiteral("--profile"), QStringLiteral("工作 spaces"), QString()}},
                                 {QStringLiteral("workingDirectory"), folderPath}};
        QVERIFY(editor->setButton(
            0,
            {{QStringLiteral("kind"), QStringLiteral("program")}, {QStringLiteral("name"), QStringLiteral("Original")}, {QStringLiteral("target"), target}}));
        const auto id = button().value(QStringLiteral("id"));
        QVERIFY(click(QStringLiteral("panelSlot-0")));
        QTRY_VERIFY(dialog->property("visible").toBool());
        QVERIFY(find(QStringLiteral("panelProgramAdvanced"))->property("checked").toBool());
        QVERIFY(saveEvidence(QStringLiteral("program-advanced")));
        QVERIFY(set(QStringLiteral("panelButtonName"), "text", QStringLiteral("Renamed")));
        QVERIFY(set(QStringLiteral("panelProgramAdvanced"), "checked", false));
        QVERIFY(click(QStringLiteral("panelButtonSave")));
        QTRY_VERIFY(!dialog->property("visible").toBool());
        QCOMPARE(button().value(QStringLiteral("target")).toMap(), target);
        QCOMPARE(button().value(QStringLiteral("id")), id);
        const auto saved = editor->config();
        QVERIFY(click(QStringLiteral("panelSlot-0")));
        QTRY_VERIFY(dialog->property("visible").toBool());
        QVERIFY(set(QStringLiteral("panelProgramArguments"), "text", QStringLiteral("[1]")));
        QVERIFY(click(QStringLiteral("panelButtonSave")));
        QVERIFY(dialog->property("visible").toBool());
        QVERIFY(!dialog->property("validationError").toString().isEmpty());
        QCOMPARE(editor->config(), saved);
        QVERIFY(click(QStringLiteral("panelButtonCancel")));
    }
    void cancelDeleteAndConcurrentEditPreserveCorrectConfiguration()
    {
        QVERIFY(editor->setButton(0, website(QStringLiteral("Original"))));
        QVERIFY(editor->setButton(3, website(QStringLiteral("Unchanged"))));
        const auto saved = editor->config();
        QVERIFY(click(QStringLiteral("panelSlot-0")));
        QTRY_VERIFY(dialog->property("visible").toBool());
        QVERIFY(set(QStringLiteral("panelButtonName"), "text", QStringLiteral("Discarded")));
        QVERIFY(click(QStringLiteral("panelButtonCancel")));
        QTRY_VERIFY(!dialog->property("visible").toBool());
        QCOMPARE(editor->config(), saved);
        QVERIFY(click(QStringLiteral("panelSlot-0")));
        QTRY_VERIFY(dialog->property("visible").toBool());
        QVERIFY(editor->setButton(0, website(QStringLiteral("New content"))));
        const auto newer = editor->config();
        QVERIFY(click(QStringLiteral("panelButtonSave")));
        QVERIFY(dialog->property("visible").toBool());
        QCOMPARE(editor->error(), QStringLiteral("edit_conflict"));
        QCOMPARE(editor->config(), newer);
        QVERIFY(click(QStringLiteral("panelButtonDelete")));
        QCOMPARE(editor->config(), newer);
        QVERIFY(click(QStringLiteral("panelButtonCancel")));
        QTRY_VERIFY(!dialog->property("visible").toBool());
        QVERIFY(click(QStringLiteral("panelSlot-0")));
        QTRY_VERIFY(dialog->property("visible").toBool());
        const auto untouched = button(3);
        QVERIFY(click(QStringLiteral("panelButtonDelete")));
        QTRY_VERIFY(!dialog->property("visible").toBool());
        QVERIFY(button().isEmpty());
        QCOMPARE(button(3), untouched);
        QCOMPARE(editor->currentPage().value(QStringLiteral("slots")).toList().size(), 18);
    }
    void websiteAutoNameDoesNotExposeCredentials()
    {
        QVERIFY(click(QStringLiteral("panelSlot-0")));
        QTRY_VERIFY(dialog->property("visible").toBool());
        QVERIFY(set(QStringLiteral("panelButtonType"), "currentIndex", 1));
        QVERIFY(set(QStringLiteral("panelButtonTarget"), "text", QStringLiteral("HTTPS://user:secret@example.com/path?q=1#hash")));
        QVERIFY(click(QStringLiteral("panelButtonSave")));
        QTRY_VERIFY(!dialog->property("visible").toBool());
        QCOMPARE(button().value(QStringLiteral("name")).toString(), QStringLiteral("example.com"));
    }
    void invalidFileRemainsInDialogWithInlineError()
    {
        const auto saved = editor->config();
        QVERIFY(click(QStringLiteral("panelSlot-0")));
        QTRY_VERIFY(dialog->property("visible").toBool());
        QVERIFY(set(QStringLiteral("panelButtonType"), "currentIndex", 2));
        QVERIFY(set(QStringLiteral("panelButtonTarget"), "text", QString(documentPath + QStringLiteral(".missing"))));
        QVERIFY(click(QStringLiteral("panelButtonSave")));
        QVERIFY(dialog->property("visible").toBool());
        QVERIFY(!dialog->property("validationError").toString().isEmpty());
        QCOMPARE(editor->config(), saved);
        QVERIFY(click(QStringLiteral("panelButtonCancel")));
    }
    void smallWindowKeepsFooterReachableAndFormScrollable()
    {
        QVERIFY(click(QStringLiteral("panelSlot-0")));
        QTRY_VERIFY(dialog->property("visible").toBool());
        QVERIFY(set(QStringLiteral("panelProgramAdvanced"), "checked", true));
        view->resize(760, 420);
        QTRY_VERIFY(dialog->property("height").toReal() <= 388);
        auto *scroll = find(QStringLiteral("panelButtonScroll"));
        QVERIFY(scroll);
        QTRY_VERIFY(scroll->property("contentHeight").toReal() > scroll->height());
        QVERIFY(saveEvidence(QStringLiteral("small-window")));
        QVERIFY(click(QStringLiteral("panelButtonCancel")));
        QTRY_VERIFY(!dialog->property("visible").toBool());
    }
    void singleModeHidesPageControlsAndKeepsPages()
    {
        QVERIFY(editor->setMode(QStringLiteral("pages")));
        QVERIFY(editor->addPage());
        const auto second = editor->currentPageId();
        QTRY_VERIFY(find(QStringLiteral("panelAddPage"))->isVisible());
        QVERIFY(editor->setMode(QStringLiteral("single")));
        QTRY_VERIFY(!find(QStringLiteral("panelAddPage"))->isVisible());
        QVERIFY(!find(QStringLiteral("panelDeletePage"))->isVisible());
        QVERIFY(!find(QStringLiteral("panelPage-1"))->isVisible());
        QCOMPARE(editor->currentPageId(), editor->config().value(QStringLiteral("homePageId")).toString());
        QCOMPARE(editor->config().value(QStringLiteral("pages")).toList().size(), 2);
        QVERIFY(editor->setMode(QStringLiteral("pages")));
        QTRY_VERIFY(find(QStringLiteral("panelPage-1"))->isVisible());
        QVERIFY(click(QStringLiteral("panelPage-1")));
        QCOMPARE(editor->currentPageId(), second);
        QSignalSpy configChanges(editor.get(), &ControlPanel::PanelEditor::configChanged);
        auto *home = find(QStringLiteral("panelPage-0"));
        QVERIFY(home);
        QTest::mouseMove(view.get(), home->mapToScene(QPointF(home->width() / 2, home->height() / 2)).toPoint());
        QTRY_COMPARE(editor->currentPageId(), editor->config().value(QStringLiteral("homePageId")).toString());
        QCOMPARE(configChanges.count(), 0);
        QVERIFY(saveEvidence(QStringLiteral("multiple-pages")));
    }
    void fileDropIsCopyOnlyAndNeverChangesSource()
    {
        QMimeData data;
        data.setUrls({QUrl::fromLocalFile(documentPath)});
        QCOMPARE(drop(4, data, Qt::CopyAction | Qt::MoveAction), Qt::CopyAction);
        QCOMPARE(button(4).value(QStringLiteral("target")).toMap().value(QStringLiteral("path")).toString(), documentPath);
        QFile file(documentPath);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("owned fixture\n"));
        const auto saved = editor->config();
        QCOMPARE(drop(5, data, Qt::MoveAction), Qt::IgnoreAction);
        QCOMPARE(editor->config(), saved);
        data.setUrls({QUrl::fromLocalFile(documentPath), QUrl::fromLocalFile(folderPath)});
        QCOMPARE(drop(5, data, Qt::CopyAction), Qt::IgnoreAction);
        QCOMPARE(editor->config(), saved);
    }
    void internalDropChecksContextAndRejectsMalformedPayload()
    {
        QVERIFY(editor->setButton(0, website(QStringLiteral("Source"))));
        const auto source = button();
        QMimeData data;
        const QString format = QStringLiteral("application/x-kdeconnect-slot");
        data.setData(format, QJsonDocument::fromVariant(editor->editContext(0)).toJson(QJsonDocument::Compact));
        QCOMPARE(drop(17, data, Qt::MoveAction), Qt::MoveAction);
        QCOMPARE(button(17), source);
        QVERIFY(button().isEmpty());
        const auto saved = editor->config();
        QCOMPARE(drop(5, data, Qt::MoveAction), Qt::IgnoreAction);
        QCOMPARE(editor->config(), saved);
        for (const auto &invalid : {QByteArray(""), QByteArray("0"), QByteArray("{"), QByteArray("[]")}) {
            data.setData(format, invalid);
            QCOMPARE(drop(5, data, Qt::MoveAction), Qt::IgnoreAction);
            QCOMPARE(editor->config(), saved);
        }
        data.clear();
        data.setData(QStringLiteral("application/x-kdeconnect-preset"), "{broken");
        QCOMPARE(drop(5, data, Qt::CopyAction), Qt::IgnoreAction);
    }
    void staleDropErrorCanBeDismissedAndEditingContinues_data()
    {
        QTest::addColumn<int>("input");
        QTest::newRow("keyboard-space") << 1;
        QTest::newRow("keyboard-return") << 2;
        QTest::newRow("keyboard-enter") << 3;
        QTest::newRow("mouse") << 0;
    }
    void staleDropErrorCanBeDismissedAndEditingContinues()
    {
        QFETCH(int, input);
        auto *shortcut = view->rootObject()->findChild<QObject *>(QStringLiteral("panelErrorConfirmShortcut"));
        QVERIFY(shortcut);
        QVERIFY(!shortcut->property("enabled").toBool());
        QVERIFY(editor->setButton(0, website(QStringLiteral("Source"))));
        QMimeData data;
        const QString format = QStringLiteral("application/x-kdeconnect-slot");
        data.setData(format, QJsonDocument::fromVariant(editor->editContext(0)).toJson(QJsonDocument::Compact));
        QCOMPARE(drop(17, data, Qt::MoveAction), Qt::MoveAction);
        const auto saved = editor->config();
        QCOMPARE(drop(5, data, Qt::MoveAction), Qt::IgnoreAction);
        QCOMPARE(editor->config(), saved);

        auto *message = view->rootObject()->findChild<QObject *>(QStringLiteral("panelErrorMessage"));
        QVERIFY(message);
        QTRY_VERIFY(message->property("visible").toBool());
        QTRY_VERIFY(shortcut->property("enabled").toBool());
        QTRY_VERIFY(QGuiApplication::focusWindow());
        QTRY_VERIFY(QGuiApplication::focusWindow() != view.get());
        auto *popupWindow = qobject_cast<QQuickWindow *>(QGuiApplication::focusWindow());
        QVERIFY(popupWindow);
        const auto findButton = [](auto &&self, QQuickItem *item) -> QQuickItem * {
            if (item->inherits("QQuickAbstractButton") && item->isVisible())
                return item;
            for (auto *child : item->childItems())
                if (auto *found = self(self, child))
                    return found;
            return nullptr;
        };
        if (input == 1) {
            QTest::keyClick(popupWindow, Qt::Key_Tab);
            QTest::keyClick(popupWindow, Qt::Key_Space);
        } else if (input == 2 || input == 3) {
            QTest::keyClick(popupWindow, input == 2 ? Qt::Key_Return : Qt::Key_Enter);
        } else {
            auto *button = findButton(findButton, popupWindow->contentItem());
            QVERIFY(button);
            const QPoint center = button->mapToScene(QPointF(button->width() / 2, button->height() / 2)).toPoint();
            QTest::mouseClick(popupWindow, Qt::LeftButton, Qt::NoModifier, center);
        }
        QTRY_VERIFY(!message->property("visible").toBool());
        QTRY_VERIFY(!shortcut->property("enabled").toBool());
        QVERIFY(editor->setButton(0, website(QStringLiteral("After error"))));
        QCOMPARE(button().value(QStringLiteral("name")).toString(), QStringLiteral("After error"));
    }
    void libraryDropCreatesIndependentButtonAndLeavesLibraryIntact()
    {
        const auto presets = view->rootObject()->property("presets").value<QJSValue>().toVariant().toList();
        QCOMPARE(presets.size(), 14);
        QMimeData data;
        data.setData(QStringLiteral("application/x-kdeconnect-preset"), QJsonDocument::fromVariant(presets[0]).toJson(QJsonDocument::Compact));
        QCOMPARE(drop(2, data, Qt::CopyAction), Qt::CopyAction);
        QCOMPARE(button(2).value(QStringLiteral("target")).toMap().value(QStringLiteral("action")).toString(), QStringLiteral("thisPc"));
        QCOMPARE(drop(3, data, Qt::CopyAction), Qt::CopyAction);
        QVERIFY(button(2).value(QStringLiteral("id")) != button(3).value(QStringLiteral("id")));
        QCOMPARE(view->rootObject()->property("presets").value<QJSValue>().toVariant().toList(), presets);
    }
};
QTEST_MAIN(PanelButtonUiTest)
#include "panelbuttonuitest.moc"
