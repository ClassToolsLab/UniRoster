/**
 * @file rosterpage.cpp
 * @brief 统一名单容器实现。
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
#include "rosterpage.h"

#include "rostereditor.h"

#include "RosterCore/RosterStore.h"

#include "WECore/config/WCoreSettings.h"
#include "WECore/plugin/wplugin.h"
#include "WECore/plugin/wplugindata.h"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSizePolicy>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>

#include <utility>

RosterPage::RosterPage(QWidget *parent) : QWidget(parent) {
    buildUi();
    loadFromDisk();

    m_saveTimer = new QTimer(this);
    m_saveTimer->setSingleShot(true);
    m_saveTimer->setInterval(400);
    connect(m_saveTimer, &QTimer::timeout, this, &RosterPage::persist);

    m_watcher = new QFileSystemWatcher(this);
    connect(m_watcher, &QFileSystemWatcher::directoryChanged, this,
            &RosterPage::onExternalFileChanged);
    if (!rt::RosterStore::sharedRostersFilePath().isEmpty()) {
        const QString dir =
            QFileInfo(rt::RosterStore::sharedRostersFilePath()).absolutePath();
        if (QDir(dir).exists())
            m_watcher->addPath(dir);
    }
}

void RosterPage::buildUi() {
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(8);

    auto makeBtn = [this](const QString &text) {
        auto *btn = new QPushButton(text, this);
        btn->setMaximumHeight(30);
        btn->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
        return btn;
    };

    // 顶部按钮并排一行
    auto *toolRow = new QHBoxLayout();
    auto *addRosterBtn = makeBtn(QStringLiteral("新建名单"));
    auto *renameRosterBtn = makeBtn(QStringLiteral("重命名"));
    auto *removeRosterBtn = makeBtn(QStringLiteral("删除名单"));
    auto *importJsonBtn = makeBtn(QStringLiteral("导入 JSON"));
    importJsonBtn->setToolTip(QStringLiteral("从本程序导出的 JSON 文件导入成员名单"));
    auto *exportJsonBtn = makeBtn(QStringLiteral("导出 JSON"));
    exportJsonBtn->setToolTip(QStringLiteral("导出为统一 JSON"));
    auto *importCsvBtn = makeBtn(QStringLiteral("导入 CSV"));
    importCsvBtn->setToolTip(QStringLiteral(
        "从 CSV 文件导入成员名单（支持 UTF-8/BOM 与常见表头）"));
    auto *exportCsvBtn = makeBtn(QStringLiteral("导出 CSV"));
    exportCsvBtn->setToolTip(QStringLiteral("导出为 UTF-8 带 BOM 的 CSV，Excel 可直接打开"));
    auto *reloadBtn = makeBtn(QStringLiteral("重新加载"));
    auto *saveBtn = makeBtn(QStringLiteral("全部保存"));
    toolRow->addWidget(new QLabel(QStringLiteral("名单："), this));
    toolRow->addWidget(addRosterBtn);
    toolRow->addWidget(renameRosterBtn);
    toolRow->addWidget(removeRosterBtn);
    toolRow->addSpacing(12);
    toolRow->addWidget(importJsonBtn);
    toolRow->addWidget(exportJsonBtn);
    toolRow->addWidget(importCsvBtn);
    toolRow->addWidget(exportCsvBtn);
    toolRow->addSpacing(12);
    toolRow->addWidget(reloadBtn);
    toolRow->addWidget(saveBtn);
    // 只有作为独立应用时才提供框架设置入口。
    QPushButton *coreSettingsBtn = nullptr;
    if (PPlugin &&
        (PPlugin->isActiveMainWidget() || PPlugin->initArg() == QStringLiteral("start"))) {
        coreSettingsBtn = makeBtn(QStringLiteral("WECore 设置..."));
        toolRow->addWidget(coreSettingsBtn);
    }
    toolRow->addStretch(1);
    root->addLayout(toolRow);

    m_tabs = new QTabWidget(this);
    m_tabs->setTabsClosable(false);
    m_tabs->setMovable(false);
    root->addWidget(m_tabs, 1);

    m_status = new QLabel(this);
    m_status->setWordWrap(true);
    root->addWidget(m_status);

    connect(addRosterBtn, &QPushButton::clicked, this, &RosterPage::onAddRoster);
    connect(renameRosterBtn, &QPushButton::clicked, this, &RosterPage::onRenameRoster);
    connect(removeRosterBtn, &QPushButton::clicked, this, &RosterPage::onRemoveRoster);
    connect(importJsonBtn, &QPushButton::clicked, this, &RosterPage::onImportJson);
    connect(exportJsonBtn, &QPushButton::clicked, this, &RosterPage::onExportJson);
    connect(importCsvBtn, &QPushButton::clicked, this, &RosterPage::onImportCsv);
    connect(exportCsvBtn, &QPushButton::clicked, this, &RosterPage::onExportCsv);
    connect(reloadBtn, &QPushButton::clicked, this, &RosterPage::onReload);
    connect(saveBtn, &QPushButton::clicked, this, &RosterPage::onSave);
    if (coreSettingsBtn)
        connect(coreSettingsBtn, &QPushButton::clicked, this, [this]() {
            we::config::WCoreSettings::showDialog(this);
        });
}

// ---------------------------------------------------------------- 数据装载

void RosterPage::loadFromDisk() {
    clearEditors();
    m_rosters.clear();
    QList<rt::Roster> list;
    if (rt::RosterStore::loadAll(list) && !list.isEmpty()) {
        m_rosters = list;
    } else {
        rt::Roster r;
        r.id = rt::RosterStore::newRosterId(m_rosters);
        m_rosters.append(r);
    }
    m_dirty = false;
    m_pendingExternalReload = false;
    if (m_saveTimer)
        m_saveTimer->stop();
    rebuildTabs();
    const QString path = rt::RosterStore::sharedRostersFilePath();
    m_fileStamp = path.isEmpty() ? QDateTime() : QFileInfo(path).lastModified();
    const QString dir = path.isEmpty() ? path : QFileInfo(path).absolutePath();
    setStatus(QStringLiteral("数据目录：%1（共 %2 份名单）").arg(dir).arg(m_rosters.size()));
}

void RosterPage::clearEditors() {
    if (!m_tabs)
        return;
    m_loading = true;
    while (m_tabs->count() > 0) {
        QWidget *page = m_tabs->widget(0);
        m_tabs->removeTab(0);
        delete page;
    }
    m_editors.clear();
    m_loading = false;
}

void RosterPage::rebuildTabs() {
    clearEditors();
    m_loading = true;
    for (const rt::Roster &r : std::as_const(m_rosters))
        appendEditor(r);
    m_loading = false;
}

void RosterPage::appendEditor(const rt::Roster &roster) {
    auto *editor = new RosterEditor(m_tabs);
    editor->setRoster(roster);
    m_tabs->addTab(editor,
                   roster.name.trimmed().isEmpty() ? roster.id : roster.name);
    m_editors.append(editor);
    connect(editor, &RosterEditor::changed, this, [this]() { markDirty(); });
    connect(editor, &RosterEditor::statusMessage, this, &RosterPage::setStatus);
    // 归类组类型跨名单共享：任一名单增删改归类组后，其余名单同步同一份定义。
    connect(editor, &RosterEditor::attributesChanged, this,
            [this, editor](const QList<rt::RosterAttribute> &attributes) {
                for (RosterEditor *other : std::as_const(m_editors)) {
                    if (other != editor)
                        other->applySharedAttributes(attributes);
                }
            });
    // 「复制名单」：新建一份内容相同的名单，而不是复制到剪贴板。
    connect(editor, &RosterEditor::duplicateRequested, this,
            [this, editor]() { duplicateRoster(editor); });
}

RosterEditor *RosterPage::currentEditor() const {
    const int idx = currentIndex();
    return (idx >= 0 && idx < m_editors.size()) ? m_editors.at(idx) : nullptr;
}

int RosterPage::currentIndex() const { return m_tabs ? m_tabs->currentIndex() : -1; }

void RosterPage::syncAllToModel() {
    for (int i = 0; i < m_editors.size() && i < m_rosters.size(); ++i)
        m_rosters[i] = m_editors.at(i)->roster();
}

void RosterPage::updateTabTitle(int index) {
    if (!m_tabs || index < 0 || index >= m_rosters.size())
        return;
    const rt::Roster &r = m_rosters.at(index);
    m_tabs->setTabText(index, r.name.trimmed().isEmpty() ? r.id : r.name);
}

// ---------------------------------------------------------------- 保存

void RosterPage::markDirty() {
    m_dirty = true;
    scheduleSave();
}

void RosterPage::scheduleSave() {
    if (m_saveTimer)
        m_saveTimer->start();
}

void RosterPage::persist() {
    if (m_saveTimer)
        m_saveTimer->stop();
    syncAllToModel();
    const bool ok = rt::RosterStore::saveAll(m_rosters);
    m_dirty = false;
    if (ok) {
        const QString path = rt::RosterStore::sharedRostersFilePath();
        m_fileStamp = path.isEmpty() ? QDateTime() : QFileInfo(path).lastModified();
        const QString dir = path.isEmpty() ? path : QFileInfo(path).absolutePath();
        setStatus(QStringLiteral("已保存 %1 份名单到：%2")
                      .arg(m_rosters.size())
                      .arg(dir));
    } else {
        setStatus(QStringLiteral("保存失败：无法写入统一名单文件"));
    }
    if (m_pendingExternalReload) {
        m_pendingExternalReload = false;
        QTimer::singleShot(0, this, [this]() { loadFromDiskAndRefresh(); });
    }
}

void RosterPage::setStatus(const QString &text) { m_status->setText(text); }

// ---------------------------------------------------------------- 名单增删改

void RosterPage::onAddRoster() {
    bool ok = false;
    const QString name =
        QInputDialog::getText(this, QStringLiteral("新建名单"), QStringLiteral("名单名称"),
                              QLineEdit::Normal,
                              QStringLiteral("名单%1").arg(m_rosters.size() + 1), &ok)
            .trimmed();
    if (!ok || name.isEmpty())
        return;
    rt::Roster r;
    r.id = rt::RosterStore::newRosterId(m_rosters);
    r.name = name;
    // 归类组类型跨名单共享：新名单直接沿用现有定义。
    if (!m_rosters.isEmpty())
        r.attributes = m_rosters.first().attributes;
    m_rosters.append(r);
    appendEditor(r);
    m_tabs->setCurrentIndex(m_tabs->count() - 1);
    markDirty();
    persist();
}

void RosterPage::duplicateRoster(RosterEditor *source) {
    if (!source)
        return;
    // 把表格里尚未提交的编辑写回，保证复制的是屏幕上看到的内容。
    source->commitTable();

    rt::Roster copy = source->roster();
    copy.id = rt::RosterStore::newRosterId(m_rosters);
    // 成员 id 只在单份名单内唯一：复制时重新生成，避免与源名单重号。
    for (rt::RosterMember &m : copy.members)
        m.id = rt::RosterStore::newMemberId(copy);

    const QString base = copy.name.trimmed().isEmpty()
                             ? QStringLiteral("名单")
                             : copy.name.trimmed();
    auto nameTaken = [this](const QString &candidate) {
        for (const rt::Roster &r : std::as_const(m_rosters))
            if (r.name == candidate)
                return true;
        return false;
    };
    QString name = base + QStringLiteral(" - 副本");
    for (int n = 2; nameTaken(name); ++n)
        name = base + QStringLiteral(" - 副本%1").arg(n);
    copy.name = name;

    m_rosters.append(copy);
    appendEditor(copy);
    m_tabs->setCurrentIndex(m_tabs->count() - 1);
    markDirty();
    persist();
}

void RosterPage::onRenameRoster() {
    const int idx = currentIndex();
    RosterEditor *editor = currentEditor();
    if (!editor || idx < 0 || idx >= m_rosters.size())
        return;
    bool ok = false;
    const QString name =
        QInputDialog::getText(this, QStringLiteral("重命名名单"), QStringLiteral("名单名称"),
                              QLineEdit::Normal, m_rosters.at(idx).name, &ok)
            .trimmed();
    if (!ok || name.isEmpty() || name == m_rosters.at(idx).name)
        return;
    for (int i = 0; i < m_rosters.size(); ++i) {
        if (i != idx && m_rosters.at(i).name == name) {
            QMessageBox::information(this, QStringLiteral("提示"),
                                     QStringLiteral("已有同名名单。"));
            return;
        }
    }
    m_rosters[idx].name = name;
    editor->setRosterName(name);
    updateTabTitle(idx);
    markDirty();
    persist();
}

void RosterPage::onRemoveRoster() {
    if (m_rosters.size() <= 1) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("至少需要保留一份名单。"));
        return;
    }
    const int idx = currentIndex();
    if (idx < 0 || idx >= m_rosters.size())
        return;
    if (QMessageBox::question(
            this, QStringLiteral("确认"),
            QStringLiteral("删除名单「%1」及其全部成员？").arg(m_rosters.at(idx).name)) !=
        QMessageBox::Yes)
        return;
    if (m_saveTimer)
        m_saveTimer->stop();
    m_loading = true;
    m_tabs->removeTab(idx);
    delete m_editors.takeAt(idx);
    m_loading = false;
    m_rosters.removeAt(idx);
    persist();
}

// ---------------------------------------------------------------- 导入导出

void RosterPage::onImportJson() {
    RosterEditor *editor = currentEditor();
    if (!editor)
        return;
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("导入统一名单"), QString(),
        QStringLiteral("JSON (*.json);;所有文件 (*)"));
    if (path.isEmpty())
        return;
    rt::Roster incoming;
    QString error;
    if (!rt::RosterStore::importJson(path, incoming, &error)) {
        QMessageBox::warning(this, QStringLiteral("导入失败"),
                             error.isEmpty() ? QStringLiteral("无法解析该 JSON 文件。")
                                             : error);
        return;
    }
    editor->mergeImported(incoming);
    markDirty();
    setStatus(QStringLiteral("已从 JSON 导入 %1 名成员。").arg(incoming.members.size()));
}

void RosterPage::onExportJson() {
    RosterEditor *editor = currentEditor();
    if (!editor)
        return;
    editor->commitTable();
    const QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("导出统一名单"), QStringLiteral("roster.json"),
        QStringLiteral("JSON (*.json)"));
    if (path.isEmpty())
        return;
    if (!rt::RosterStore::exportJson(path, editor->roster()))
        QMessageBox::warning(this, QStringLiteral("导出失败"),
                             QStringLiteral("无法写入目标文件。"));
}

void RosterPage::onImportCsv() {
    RosterEditor *editor = currentEditor();
    if (!editor)
        return;
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("导入统一名单"), QString(),
        QStringLiteral("CSV (*.csv);;所有文件 (*)"));
    if (path.isEmpty())
        return;
    rt::Roster incoming;
    QString error;
    if (!rt::RosterStore::importCsv(path, incoming, &error)) {
        QMessageBox::warning(this, QStringLiteral("导入失败"),
                             error.isEmpty() ? QStringLiteral("无法解析该 CSV 文件。")
                                             : error);
        return;
    }
    editor->mergeImported(incoming);
    markDirty();
    setStatus(QStringLiteral("已从 CSV 导入 %1 名成员。").arg(incoming.members.size()));
}

void RosterPage::onExportCsv() {
    RosterEditor *editor = currentEditor();
    if (!editor)
        return;
    editor->commitTable();
    const QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("导出统一名单"), QStringLiteral("roster.csv"),
        QStringLiteral("CSV (*.csv)"));
    if (path.isEmpty())
        return;
    if (!rt::RosterStore::exportCsv(path, editor->roster()))
        QMessageBox::warning(this, QStringLiteral("导出失败"),
                             QStringLiteral("无法写入目标文件。"));
}

void RosterPage::onSave() { persist(); }

void RosterPage::onReload() {
    if (m_dirty &&
        QMessageBox::question(this, QStringLiteral("确认"),
                              QStringLiteral("放弃未保存的修改并重新加载统一名单？")) !=
            QMessageBox::Yes)
        return;
    loadFromDisk();
}

// ---------------------------------------------------------------- 外部变更

void RosterPage::onExternalFileChanged() {
    const QString path = rt::RosterStore::sharedRostersFilePath();
    if (path.isEmpty())
        return;
    const QFileInfo info(path);
    if (!info.exists() || info.lastModified() == m_fileStamp)
        return;
    if (m_loading)
        return;
    if (m_dirty || (m_saveTimer && m_saveTimer->isActive())) {
        m_pendingExternalReload = true;
        return;
    }
    loadFromDiskAndRefresh();
}

void RosterPage::loadFromDiskAndRefresh() {
    QList<rt::Roster> list;
    if (!rt::RosterStore::loadAll(list) || list.isEmpty())
        return;
    const int keep = currentIndex();
    m_rosters = list;
    rebuildTabs();
    if (keep >= 0 && keep < m_tabs->count())
        m_tabs->setCurrentIndex(keep);
    const QString path = rt::RosterStore::sharedRostersFilePath();
    m_fileStamp = path.isEmpty() ? QDateTime() : QFileInfo(path).lastModified();
    setStatus(QStringLiteral("检测到其它插件更新了统一名单，已自动刷新。"));
}
