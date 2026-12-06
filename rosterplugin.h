/**
 * @file rosterplugin.h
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
#ifndef ROSTERPLUGIN_H
#define ROSTERPLUGIN_H

#include "WECore/plugin/wplugininterface.h"

#include <QObject>
#include <QString>
#include <QtPlugin>

class RosterPage;
class QMainWindow;

// 「名单」插件：维护跨插件共享的统一名单（id / 英文简写 / 中文名 / 小组 / 自定义归类组）。
// 与其他插件一样，只通过通用页面服务接口把页面注册到外壳。
class RosterPlugin : public QObject, public WPluginInterface {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID WPluginInterface_iid FILE "metadata.json")
    Q_INTERFACES(WPluginInterface)

public:
    RosterPlugin();
    ~RosterPlugin() override;

    bool init(we::WMessage &msg) override;
    void recMsg(we::WMessage &msg) override;
    bool deinit(we::WMessage &msg) override;

private:
    /// Creates the page on demand and shows it inside a standalone window that
    /// also offers the shared WECore settings (used when "Init" is "start").
    void showStandaloneWindow();

    RosterPage *m_page = nullptr;
    QMainWindow *m_window = nullptr;
    bool m_inited = false;
};

#endif // ROSTERPLUGIN_H
