/**
 * @file rosterplugin.cpp
 * @brief Roster 插件入口：向 Suite 外壳注册「名单」页面。
 *
 * @author ClassToolsLab
 *
 * Copyright 2025-2026 ClassToolsLab
 *
 * This file is part of ClassSuite.
 *
 * ClassSuite is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * ClassSuite is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with ClassSuite. If not, see <https://www.gnu.org/licenses/>.
 */
#include "rosterplugin.h"

#include "rosterpage.h"

#include "WECore/def/wedef.h"
#include "WECore/metadata/WEvent.h"
#include "WECore/plugin/wplugin.h"
#include "WECore/plugin/wplugindata.h"
#include "WECore/plugin/wpluginmessage.h"
#include "WECore/service/wserviceregistry.h"
#include "WECore/service/wuipageservice.h"
#include "WECore/we/webase.h"
#include "WECore/we/weclass.h"
#include "WECore/widget/wwidgetmanager.h"

#include <QFileInfo>
#include <QIcon>
#include <QMainWindow>
#include <QVariantMap>

using namespace we;
using namespace we::Consts;

RosterPlugin::RosterPlugin() = default;

RosterPlugin::~RosterPlugin() = default;

bool RosterPlugin::init(WMessage &msg) {
    if (m_inited)
        return false;
    m_inited = true;

    auto *weBase = qvariant_cast<WEBase *>(msg.map.value(Data::WEBase));
    auto *self = qvariant_cast<WPlugin *>(msg.map.value(Data::Plugin));
    PluginData::setData(weBase);
    PluginData::setPlugin(self);
    PluginData::setWidget(msg.object);

    // Standalone mode: the leaf config sets "Init": "start", so the plugin owns
    // the application window instead of waiting for a host page collection.
    if (self && self->initArg() == QStringLiteral("start"))
        showStandaloneWindow();

    WWidgetManager *widgetManager =
        weBase ? weBase->getWEClass()->widgetManager() : nullptr;
    WServiceRegistry *serviceRegistry =
        weBase ? weBase->getWEClass()->serviceRegistry() : nullptr;
    if (widgetManager && serviceRegistry) {
        const QString serviceName =
            QString::fromLatin1(uipages::kServiceNamePrefix) +
            (self ? self->localUuid().toString() : QStringLiteral("roster"));
        const QString topic =
            QString::fromLatin1(uipages::kTopicPrefix) + serviceName;

        // 插件只负责提供 README.md 路径，介绍页由外壳渲染。
        const QString readmePath =
            self ? QFileInfo(self->path()).dir().filePath("README.md")
                 : QString();

        widgetManager->subscribe(
            QString::fromLatin1(uipages::kTopicCollect), this,
            SubscribeFunc([this, serviceRegistry, serviceName, topic,
                           readmePath](const WEvent &) {
                if (m_page)
                    return;
                m_page = new RosterPage();
                QVariantMap metadata;
                metadata.insert(QString::fromLatin1(uipages::kMetaTitle),
                                QStringLiteral("名单"));
                QIcon appIcon;
                appIcon.addFile(QStringLiteral(":/roster/icons/app_24.png"),
                                QSize(24, 24));
                appIcon.addFile(QStringLiteral(":/roster/icons/app_48.png"),
                                QSize(48, 48));
                appIcon.addFile(QStringLiteral(":/roster/icons/app_96.png"),
                                QSize(96, 96));
                appIcon.addFile(QStringLiteral(":/roster/icons/app_512.png"),
                                QSize(512, 512));
                appIcon.addFile(QStringLiteral(":/roster/icons/app.png"),
                                QSize(1024, 1024));
                metadata.insert(QString::fromLatin1(uipages::kMetaIcon), appIcon);
                metadata.insert(QString::fromLatin1(uipages::kMetaDesc),
                                QStringLiteral("跨插件共享的统一名单"));
                metadata.insert(QString::fromLatin1(uipages::kMetaReadme),
                                readmePath);
                serviceRegistry->registerService(
                    serviceName, topic, m_page, QStringLiteral("1.0"),
                    QString::fromLatin1(uipages::kIfaceId), metadata);
            }));
    }

    return true;
}

void RosterPlugin::showStandaloneWindow() {
    if (m_window)
        return;
    if (!m_page)
        m_page = new RosterPage();

    m_window = new QMainWindow;
    m_window->setWindowTitle(QStringLiteral("UniRoster"));
    m_window->resize(1180, 760);
    m_window->setCentralWidget(m_page);
    // 框架设置入口放在页面内，窗口不再单独提供菜单。
    m_window->show();
}

void RosterPlugin::recMsg(WMessage &msg) { Q_UNUSED(msg); }

bool RosterPlugin::deinit(WMessage &msg) {
    Q_UNUSED(msg);
    if (m_window) {
        delete m_window;
        m_window = nullptr;
        m_page = nullptr;
    } else if (m_page) {
        delete m_page;
        m_page = nullptr;
    }
    return true;
}
