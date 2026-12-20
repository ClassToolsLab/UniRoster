/**
 * @file rostereditor.cpp
 * @brief 单份名单编辑器实现。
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
#include "rostereditor.h"

#include "RosterCore/RosterStore.h"

#include <QApplication>
#include <QClipboard>
#include <QHBoxLayout>
#include <QHash>
#include <QHeaderView>
#include <QInputDialog>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QSplitter>
#include <QTabWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

#include <utility>

#include <algorithm>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#elif QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#include <QStringConverter>
#else
#include <QTextCodec>
#endif

namespace {

// 把文本编码为 GBK（Windows 上直接走系统代码页 936；其它平台尝试 Qt 编码器）。
QByteArray gbkBytes(const QString &text) {
    if (text.isEmpty())
        return QByteArray();
#ifdef Q_OS_WIN
    const int length = text.size();
    const int needed =
        WideCharToMultiByte(936, 0, reinterpret_cast<const wchar_t *>(text.utf16()),
                            length, nullptr, 0, nullptr, nullptr);
    if (needed > 0) {
        QByteArray out(needed, '\0');
        if (WideCharToMultiByte(936, 0,
                                reinterpret_cast<const wchar_t *>(text.utf16()),
                                length, out.data(), needed, nullptr,
                                nullptr) == needed)
            return out;
    }
    return QByteArray();
#elif QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    if (QStringEncoder encoder("GBK"); encoder.isValid())
        return encoder.encode(text);
    if (QStringEncoder encoder("GB18030"); encoder.isValid())
        return encoder.encode(text);
    return QByteArray();
#else
    if (QTextCodec *codec = QTextCodec::codecForName("GBK"))
        return codec->fromUnicode(text);
    return QByteArray();
#endif
}

int gbkCode(const QChar &ch) {
    const QByteArray bytes = gbkBytes(QString(ch));
    if (bytes.size() != 2)
        return -1;
    return (static_cast<unsigned char>(bytes.at(0)) << 8) |
           static_cast<unsigned char>(bytes.at(1));
}

// 常见姓名用字中不在 GB2312 一级字库（按拼音排序）的补充表。
QChar supplementalInitial(const QChar &ch) {
    static const QHash<ushort, QChar> map = []() {
        QHash<ushort, QChar> result;
        const QPair<QChar, QString> groups[] = {
            {QLatin1Char('b'), QStringLiteral("蓓犇骉嫑")},
            {QLatin1Char('c'), QStringLiteral("琛")},
            {QLatin1Char('f'), QStringLiteral("霏璠")},
            {QLatin1Char('g'), QStringLiteral("菓")},
            {QLatin1Char('h'), QStringLiteral("菡昊")},
            {QLatin1Char('j'), QStringLiteral("瑾璟槿囧")},
            {QLatin1Char('k'), QStringLiteral("珂铠")},
            {QLatin1Char('l'), QStringLiteral("璐")},
            {QLatin1Char('m'), QStringLiteral("淼槑濛")},
            {QLatin1Char('p'), QStringLiteral("掱")},
            {QLatin1Char('q'), QStringLiteral("琦琪")},
            {QLatin1Char('r'), QStringLiteral("睿")},
            {QLatin1Char('s'), QStringLiteral("铄")},
            {QLatin1Char('t'), QStringLiteral("婷")},
            {QLatin1Char('w'), QStringLiteral("琬薇菀炜")},
            {QLatin1Char('x'), QStringLiteral("璇萱鑫曦馨")},
            {QLatin1Char('y'), QStringLiteral("玥瑜琰瑛钰焱垚煜妍怡懿奕熠烎")},
            {QLatin1Char('z'), QStringLiteral("蓁铮喆梓")},
        };
        for (const auto &group : groups) {
            for (const QChar c : group.second)
                result.insert(c.unicode(), group.first);
        }
        return result;
    }();
    return map.value(ch.unicode());
}

// 生成姓名拼音首字母（小写）。GB2312 一级字库按拼音排序，用各声母首字
// 的 GBK 编码作为分段边界；二级字库/无法编码的字符用补充表或跳过降级。
QString pinyinInitials(const QString &name) {
    static const int boundaries[] = {
        0xB0A1, 0xB0C5, 0xB2C1, 0xB4EE, 0xB6EA, 0xB7A2, 0xB8C1, 0xB9FE,
        0xBBF7, 0xBFA6, 0xC0AC, 0xC2E8, 0xC4C3, 0xC5B6, 0xC5BE, 0xC6DA,
        0xC8BB, 0xC8F6, 0xCBFA, 0xCDDA, 0xCEF4, 0xD1B9, 0xD4D1};
    static const char initials[] = "abcdefghjklmnopqrstwxyz";
    // GB2312 二级字库（D8A1-F7FE）按部首排列，无法用编码区间推导拼音，
    // 这里保存每个字符的拼音首字母查表，避免姓名中常见二级字被跳过。
    static const char level2Initials[] =
        "cjwgnspgcgnegypbtyyzdxykygtzjnmjqmbsgzscyjsyyfpgkbzgydywjkgkljswkpjqhyjwrdzlsgmrypywwcckznkyygttngje"
        "ykkzytcjnmcylqlypyqfqrpzslwbtgkjfyxjwzltbncxjjjjtxdttsqzycdxxhgckbphffsstybgmxlpbyllbhlxsmzmyjhsojng"
        "hdzqyklgjhsgqzhxqgkezzwyscscjxyeyxadzpmdssmzjzqjyzcjjfwqjbdzbxgznzcpwhkxhqkmwfbpbydtjzzkqhylygxfptyj"
        "yyzpszlfchmqshgmxxsxjyqdcsbbqbefsjyhwwgzkpylqbgldlcctnmayddkssngycsgxlyzaypnptsdkdylhgymylcxpycjndqj"
        "wqqxfyyfjlejpzrxccqwqqsbzkymgplbmjrqcflnymyqmsqtrbcjthztqfrxqhxmjjcjlxxgjmshzkbswyemyltxfsydsglycjqx"
        "sjnqbsctyhbftdcyjdjwyghqfrxwckqkxebptlpxjzsrmebwhjlbjslyysmdxlclqkxlhxjrzjmfqhxhwywsbhtrxxglhqhfnmgy"
        "kldyxzpylggsmtcfpajjzyljtyanjgbjplqgdzyqyaxbkysecjsznslyzhzxlzcghpxzhznytdsbcjkdlzyyfwydlebbgqyzkggl"
        "dndnyskjshdlyxbcghxypkdjmmzngmmclgwzszxzjfznmlzzthcsydbdllscddnlkjykjsycjlkohqasdknhcsganhdaashtcplc"
        "pqybsdmpjlpcjoqlcdhjjysprchnwjnlhlyyqyhwzptczgwwmzffjqqqqyxaclbhkdjxdgmmydjxzllsygxgkjrywzwyclzmssjz"
        "ldbydcpcxyhlxchyzjqsqqagmnyxpfrkssbjlyxysyglnscmhcwwmnzjjlxxhchsyzsttxrycyxbyhcsmxjsznpwgpxxtaybgajc"
        "xlyxdccwzocwkccsbnhcpdyznfcyytyckxkybsqkkytqqxfcwchcykelzqbsqyjqcclmthsywhmktlkjlycxwheqqhtqhqpqsqsc"
        "fymmdmgbwhwlgsllystlmlxpthmjhwljzyhzjxhtxjlhxrswlwzjcbxmhzqxsdzpmgfcsglsxymjshxpjxwmyqksmyplrthbxftp"
        "mhyxlchlhlzylxgsssstclsldclrpbhzhxyyfhbmgdmycnqqwlqhjjcywjzyejjdhpblqxtqkwhlchqxagtlxljxmsljhtzkzjec"
        "xjcjnmfbycsfywybjzgnysdzsqyrsljpclpwxsdwejbjcbcnaytwgmpapclyqpclzxsbnmsggfnzjjbzsfzyndxhplqkzczwalsb"
        "ccjxsyzgwkypsgxfzfcdkhjgxtlqfsgdslqwzkxtmhsbgzmjzrglyjbpmlmsxlzjqqhzyjczydjwbwjklddpmjegxyhylxhlqyqh"
        "kycwcjmyyxnatjhyccxzpcqlbzwwytwbqcmlpmyrjcccxfpznzzljplxxyztzlgdldcklyrzzgqtgjhhgjljaxfgfjzslcfdqzlc"
        "lgjdjzsnzlljpjqdcclcjxmyzftsxgcgsbrzxjqqctzhgyqtjqqlzxjylylbcyamcstylpdjbyregklzyzhlyszqlznwczcllwjq"
        "jjjkdgjzolbbzppglghtgzxyjhzmycnqcycyhbhgxkamtxyxnbskyzzgjzlqjdfcjxdygjqjjpmgwgjjjpkqsbgbmmcjssclpqpd"
        "xcdyykypcjddyygywrhjrtgznyqldkljszzgzqzjgdykshpzmtlcpwnjyfyzdjcnmwescyglbtzcgmssllyxysxsbsjsbbsgghfj"
        "lypmzjnlyywdqshzxtyywhmcyhywdbxbtlmsyyyfsxjcbdxxlhjhfssxzqhfzmzcztqcxzxrttdjhnnyzqqmtqdmmgyydxmjgdhc"
        "dyzbffallztdltfxmxqzdngwqdbdcdjdxbzgsqqddjcmbkzffxmkdmdsyyszcmljdsynsprskmkmpcklgtbqtfzswtfgglyplljz"
        "hgjjgypzltcsmcnbtjbqfkthbyzgkpbbymtdssxtbnpdkleycjnyddykzddhqhsdzsctarlltkzlgecllkjlqjaqnbdkkghpjtzq"
        "ksecshalqfmmgjnlyjbbtmlyzxdcjpldlpcqdhzycbzsczbzmsljflkrzjsnfrgjhxpdhyjybzgdlqcsezgxlblgyxtwmabchecm"
        "wyjyzlljjyhlgndjlslygkdzpzxjyyzlwcxszfgwyydlyhcljscmbjhblyzlycblydpdqysxqzbytdkyxjyycnrjmpdjgklcljbc"
        "tbjddbblblczqrppxjcjlzcshltoljnmdddlngkathqhjhykheznmshrphqqjchgmfprxhjgdychghlyrzqlcyqjnzsqtkqjymsz"
        "swlcfqqqxyfggyptqwlmcrnfkkfsyylqbmqammmyxctpshcptxxzzsmphpshmclmldqfyqxszyjdjjzzhqpdszglstjbckbxyqzy"
        "sgpsxqzqzrqtbdkyxzkhhgflbcsmdldgdzdblzyycxnncsybzbfglzzxswmsccmqnjqsbdqsjtxxmbltxzclzshzcxrqjgjylxzf"
        "jphymzqqydfqjjlzznzjsdgzygctxmzysctlkphtxhtlbjxjlxscdqxcbbtjfqzfsltjbtkqbxxjjljchczdbzjdczjdcprnpqcj"
        "pfczlclzxzdmxmphjsgzgszzqjylwtjpfsyaxmcjbtzkycwmytzsjjlqcqlwzmalbxyfbpnlsfhtgjwejjxxglljstgshjqlzfkc"
        "gnndszfdeqfhbsaqtgylbxmmygszldydqmjjrgbjtkgdhgkblqkbdmbylxwcxyttybkmrtjzxqjbhlmhmjjzmqasldcyxyqdlqca"
        "fywyxqhz";
    constexpr int boundaryCount =
        int(sizeof(boundaries) / sizeof(boundaries[0]));
    QString result;
    for (const QChar ch : name) {
        const ushort u = ch.unicode();
        if ((u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') ||
            (u >= '0' && u <= '9')) {
            result.append(ch.toLower());
            continue;
        }
        if (u < 0x80)
            continue;
        const int code = gbkCode(ch);
        const QChar supplement = supplementalInitial(ch);
        if (!supplement.isNull()) {
            result.append(supplement);
            continue;
        }
        if (code <= 0)
            continue;
        const int high = code >> 8;
        const int low = code & 0xFF;
        // Only real GB2312 cells are valid here. GBK extension characters may
        // fall into the numeric range while having a low byte outside A1-FE;
        // treating them as GB2312 would index the wrong row or read out of bounds.
        const bool gb2312LowValid = low >= 0xA1 && low <= 0xFE;
        if (high >= 0xD8 && high <= 0xF7 && gb2312LowValid) {
            // 32 rows x 94 cells, continuous inside the GB2312 level-2 area.
            const int index = (high - 0xD8) * 94 + (low - 0xA1);
            const char initial = level2Initials[index];
            if (initial >= 'a' && initial <= 'z') {
                result.append(QLatin1Char(initial));
                continue;
            }
        }
        if (high < 0xB0 || high > 0xD7 || !gb2312LowValid)
            continue;
        int index = 0;
        for (int i = 0; i < boundaryCount; ++i) {
            if (code >= boundaries[i])
                index = i;
            else
                break;
        }
        result.append(QLatin1Char(initials[index]));
    }
    return result;
}

/// 数据列按内容自适应后的宽度范围：太短时保证可读，太长时不挤掉其它列。
constexpr int kMinColumnWidth = 88;
constexpr int kMaxColumnWidth = 220;

/// 两份归类组定义集合是否完全一致（含顺序），用于跳过无变化的同步。
bool sameAttributes(const QList<rt::RosterAttribute> &a,
                    const QList<rt::RosterAttribute> &b) {
    if (a.size() != b.size())
        return false;
    for (int i = 0; i < a.size(); ++i) {
        if (a.at(i).key != b.at(i).key || a.at(i).name != b.at(i).name ||
            a.at(i).options != b.at(i).options)
            return false;
    }
    return true;
}

/// 多选时把被双击项一并纳入。
QStringList doubleClickIds(QListWidget *list, QListWidgetItem *item) {
    QStringList ids;
    for (QListWidgetItem *it : list->selectedItems())
        ids << it->data(Qt::UserRole).toString();
    if (item) {
        const QString id = item->data(Qt::UserRole).toString();
        if (!ids.contains(id))
            ids << id;
    }
    return ids;
}

int groupSortValue(const QString &a, const QString &b) {
    bool oka = false, okb = false;
    const int na = a.toInt(&oka);
    const int nb = b.toInt(&okb);
    if (oka && okb)
        return na < nb ? -1 : (na > nb ? 1 : 0);
    if (oka != okb)
        return oka ? -1 : 1;
    return QString::compare(a, b);
}

} // namespace

RosterEditor::RosterEditor(QWidget *parent) : QWidget(parent) { buildUi(); }

void RosterEditor::buildUi() {
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);
    root->setSpacing(8);

    // 顶部：编辑模式切换 + 复制名单
    auto *top = new QHBoxLayout();
    m_enterBtn = new QPushButton(QStringLiteral("进入编辑"), this);
    m_exitBtn = new QPushButton(QStringLiteral("退出编辑"), this);
    auto *copyBtn = new QPushButton(QStringLiteral("复制名单"), this);
    copyBtn->setToolTip(QStringLiteral("以当前名单为模板创建一份新名单"));
    m_modeLabel = new QLabel(this);
    m_modeLabel->setStyleSheet(QStringLiteral("color:#666666;"));
    top->addWidget(m_enterBtn);
    top->addWidget(m_exitBtn);
    top->addWidget(copyBtn);
    top->addSpacing(8);
    top->addWidget(m_modeLabel, 1);
    root->addLayout(top);

    // 操作提示放在按钮下方通栏，避免挤占表格宽度。
    auto *hint = new QLabel(
        QStringLiteral("进入编辑后可直接在表格中编辑，Ctrl+C / Ctrl+X / Ctrl+V 按通用表格"
                       "（制表符分隔）复制粘贴，末尾会自动追加空行。退出编辑时统一校验："
                       "学号、编号、简写名须唯一，学号与编号只能是数字。"
                       "选中行后按 Delete 可删除整行，或用「插入行」在当前位置上方插入。"),
        this);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color:#666666;"));
    root->addWidget(hint);

    connect(m_enterBtn, &QPushButton::clicked, this, &RosterEditor::enterEditMode);
    connect(m_exitBtn, &QPushButton::clicked, this, [this]() { exitEditMode(); });
    connect(copyBtn, &QPushButton::clicked, this,
            [this]() { emit duplicateRequested(); });

    auto *tabs = new QTabWidget(this);
    root->addWidget(tabs, 1);

    // ---- 成员名单页 ----
    auto *memberPage = new QWidget(this);
    auto *memberRoot = new QHBoxLayout(memberPage);
    memberRoot->setContentsMargins(4, 4, 4, 4);
    memberRoot->setSpacing(12);

    // 左：归类组定义
    auto *left = new QVBoxLayout();
    left->setSpacing(6);
    left->addWidget(new QLabel(QStringLiteral("归类组"), memberPage));
    m_attrList = new QListWidget(memberPage);
    m_attrList->setMaximumWidth(150);
    m_attrList->setMinimumWidth(110);
    // 双击（或选中后按 F2）直接就地改名，不再弹对话框。
    m_attrList->setEditTriggers(QAbstractItemView::DoubleClicked |
                                QAbstractItemView::EditKeyPressed);
    left->addWidget(m_attrList, 1);
    auto *addAttrBtn = new QPushButton(QStringLiteral("添加归类组"), memberPage);
    auto *delAttrBtn = new QPushButton(QStringLiteral("删除"), memberPage);
    auto *attrRow = new QHBoxLayout();
    attrRow->addWidget(addAttrBtn);
    attrRow->addWidget(delAttrBtn);
    left->addLayout(attrRow);
    memberRoot->addLayout(left, 0);

    // 右：成员表格
    auto *right = new QVBoxLayout();
    right->setSpacing(6);
    m_table = new QTableWidget(0, ColFirstAttribute, memberPage);
    m_table->verticalHeader()->setVisible(true);
    m_table->verticalHeader()->setDefaultSectionSize(24);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_table->horizontalHeader()->setStretchLastSection(false);
    m_table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_table->setSelectionBehavior(QAbstractItemView::SelectItems);
    m_table->setWordWrap(false);
    m_table->installEventFilter(this);
    right->addWidget(m_table, 1);

    auto *rowBtns = new QHBoxLayout();
    auto *insertRowBtn = new QPushButton(QStringLiteral("插入行"), memberPage);
    insertRowBtn->setToolTip(QStringLiteral("在当前行上方插入一个空行"));
    auto *delRowBtn = new QPushButton(QStringLiteral("删除选中行"), memberPage);
    auto *clearBtn = new QPushButton(QStringLiteral("清空名单"), memberPage);
    auto *genInitialsBtn = new QPushButton(QStringLiteral("自动生成简写"), memberPage);
    genInitialsBtn->setToolTip(
        QStringLiteral("根据中文名生成拼音首字母简写，仅填充简写名为空的行；重复时自动追加数字"));
    rowBtns->addWidget(insertRowBtn);
    rowBtns->addWidget(delRowBtn);
    rowBtns->addWidget(clearBtn);
    rowBtns->addWidget(genInitialsBtn);
    rowBtns->addStretch(1);
    rowBtns->addWidget(new QLabel(QStringLiteral("行数"), memberPage));
    m_rowSpin = new QSpinBox(memberPage);
    m_rowSpin->setRange(0, 9999);
    m_rowSpin->setToolTip(QStringLiteral("直接设置表格行数，例如输入 50 创建 50 行"));
    auto *applyRowsBtn = new QPushButton(QStringLiteral("设置行数"), memberPage);
    rowBtns->addWidget(m_rowSpin);
    rowBtns->addWidget(applyRowsBtn);
    right->addLayout(rowBtns);
    memberRoot->addLayout(right, 1);
    tabs->addTab(memberPage, QStringLiteral("成员名单"));

    // ---- 小组页（参照 PlainSeat）----
    auto *groupPage = new QWidget(this);
    auto *groupRoot = new QHBoxLayout(groupPage);
    groupRoot->setContentsMargins(4, 4, 4, 4);
    groupRoot->setSpacing(16);

    auto *gLeft = new QVBoxLayout();
    gLeft->setSpacing(6);
    gLeft->addWidget(new QLabel(QStringLiteral("小组"), groupPage));
    m_groupList = new QListWidget(groupPage);
    m_groupList->setMaximumWidth(180);
    m_groupList->setEditTriggers(QAbstractItemView::DoubleClicked |
                                 QAbstractItemView::EditKeyPressed);
    gLeft->addWidget(m_groupList, 1);
    auto *gBtnRow = new QHBoxLayout();
    auto *addGroupBtn = new QPushButton(QStringLiteral("+"), groupPage);
    addGroupBtn->setToolTip(QStringLiteral("新增小组"));
    addGroupBtn->setFixedWidth(32);
    auto *removeGroupBtn = new QPushButton(QStringLiteral("-"), groupPage);
    removeGroupBtn->setToolTip(QStringLiteral("删除小组"));
    removeGroupBtn->setFixedWidth(32);
    gBtnRow->addWidget(addGroupBtn);
    gBtnRow->addWidget(removeGroupBtn);
    gBtnRow->addStretch(1);
    gLeft->addLayout(gBtnRow);
    groupRoot->addLayout(gLeft, 0);

    auto *gRight = new QVBoxLayout();
    gRight->setSpacing(6);
    gRight->addWidget(new QLabel(QStringLiteral("成员分配（双击即可移动）"), groupPage));
    auto *lists = new QHBoxLayout();
    auto *unBox = new QVBoxLayout();
    unBox->addWidget(new QLabel(QStringLiteral("未分配"), groupPage));
    m_unassigned = new QListWidget(groupPage);
    m_unassigned->setSelectionMode(QAbstractItemView::ExtendedSelection);
    unBox->addWidget(m_unassigned, 1);
    lists->addLayout(unBox, 1);
    auto *asBox = new QVBoxLayout();
    asBox->addWidget(new QLabel(QStringLiteral("本组成员"), groupPage));
    m_assigned = new QListWidget(groupPage);
    m_assigned->setSelectionMode(QAbstractItemView::ExtendedSelection);
    asBox->addWidget(m_assigned, 1);
    lists->addLayout(asBox, 1);
    gRight->addLayout(lists, 1);
    auto *autoBtn = new QPushButton(QStringLiteral("自动均分"), groupPage);
    auto *gRow = new QHBoxLayout();
    gRow->addWidget(autoBtn);
    gRow->addStretch(1);
    gRight->addLayout(gRow);
    groupRoot->addLayout(gRight, 1);
    tabs->addTab(groupPage, QStringLiteral("小组"));

    // 信号
    connect(addAttrBtn, &QPushButton::clicked, this, &RosterEditor::onAddAttribute);
    connect(m_attrList, &QListWidget::itemChanged, this,
            &RosterEditor::onAttributeRenamed);
    connect(delAttrBtn, &QPushButton::clicked, this, &RosterEditor::onRemoveAttribute);
    connect(delRowBtn, &QPushButton::clicked, this,
            &RosterEditor::onDeleteSelectedRows);
    connect(insertRowBtn, &QPushButton::clicked, this, &RosterEditor::onInsertRow);
    connect(clearBtn, &QPushButton::clicked, this, &RosterEditor::onClearMembers);
    connect(genInitialsBtn, &QPushButton::clicked, this,
            &RosterEditor::onGenerateInitials);
    connect(applyRowsBtn, &QPushButton::clicked, this, &RosterEditor::onApplyRowCount);
    connect(m_table, &QTableWidget::itemChanged, this, &RosterEditor::onTableEdited);
    connect(m_table->horizontalHeader(), &QHeaderView::sectionClicked, this,
            [this](int section) {
                if (section == m_addColumn)
                    onAddAttribute();
            });
    connect(m_groupList, &QListWidget::currentItemChanged, this,
            [this](QListWidgetItem *, QListWidgetItem *) { onGroupSelected(); });
    connect(m_groupList, &QListWidget::itemChanged, this,
            &RosterEditor::onGroupItemChanged);
    connect(addGroupBtn, &QPushButton::clicked, this, &RosterEditor::onAddGroup);
    connect(removeGroupBtn, &QPushButton::clicked, this, &RosterEditor::onRemoveGroup);
    connect(m_unassigned, &QListWidget::itemDoubleClicked, this,
            &RosterEditor::onAssignDoubleClick);
    connect(m_assigned, &QListWidget::itemDoubleClicked, this,
            &RosterEditor::onUnassignDoubleClick);
    connect(autoBtn, &QPushButton::clicked, this, &RosterEditor::onAutoSplitGroups);

    setTableEditable(false);
    updateModeUi();
}

void RosterEditor::setRoster(const rt::Roster &roster) {
    m_roster = roster;
    m_editMode = false;
    m_dirty = false;
    ensureGroupsFromMembers();
    rebuildAttributeList();
    rebuildTable();
    rebuildGroupList();
    setTableEditable(false);
    updateModeUi();
}

void RosterEditor::setRosterName(const QString &name) { m_roster.name = name; }

void RosterEditor::applySharedAttributes(
    const QList<rt::RosterAttribute> &attributes) {
    if (sameAttributes(m_roster.attributes, attributes))
        return;
    // 归类组类型跨名单共享：只同步定义。被删除的归类组连带清掉成员取值；
    // 改名表现为「旧 key 消失 + 新 key 出现」，此时把取值迁移到新 key。
    QSet<QString> oldKeys;
    for (const rt::RosterAttribute &a : std::as_const(m_roster.attributes))
        oldKeys.insert(a.key);
    QSet<QString> newKeys;
    for (const rt::RosterAttribute &a : std::as_const(attributes))
        newKeys.insert(a.key);
    const QSet<QString> removed = oldKeys - newKeys;
    const QSet<QString> added = newKeys - oldKeys;
    const bool renamed = removed.size() == 1 && added.size() == 1;
    const QString renamedFrom =
        renamed ? *removed.constBegin() : QString();
    const QString renamedTo = renamed ? *added.constBegin() : QString();

    for (rt::RosterMember &m : m_roster.members) {
        for (const QString &key : removed) {
            const QString value = m.attributes.take(key);
            if (key == renamedFrom && !renamedTo.isEmpty() && !value.isEmpty())
                m.attributes.insert(renamedTo, value);
        }
    }

    m_roster.attributes = attributes;
    rebuildAttributeList();
    rebuildTable();
    if (m_editMode) {
        setTableEditable(true);
        appendTrailingEmptyRow();
    }
    m_dirty = true;
    emit changed();
}

void RosterEditor::updateModeUi() {
    if (m_enterBtn)
        m_enterBtn->setEnabled(!m_editMode);
    if (m_exitBtn)
        m_exitBtn->setEnabled(m_editMode);
    if (m_modeLabel)
        m_modeLabel->setText(m_editMode
                                 ? QStringLiteral("编辑中：修改后请点击「退出编辑」保存")
                                 : QStringLiteral("只读：点击「进入编辑」开始修改"));
}

void RosterEditor::setTableEditable(bool editable) {
    if (!m_table)
        return;
    if (editable) {
        m_table->setEditTriggers(QAbstractItemView::DoubleClicked |
                                 QAbstractItemView::SelectedClicked |
                                 QAbstractItemView::EditKeyPressed |
                                 QAbstractItemView::AnyKeyPressed);
    } else {
        m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        m_table->setCurrentItem(nullptr);
    }
}

// ---------------------------------------------------------------- 表格构建

void RosterEditor::rebuildAttributeList() {
    // 列表项直接显示名称（双击就地改名），可选值放到悬停提示里，避免编辑时
    // 把「名称（选项）」整串当成新名称。
    const QSignalBlocker blocker(m_attrList);
    m_attrList->clear();
    for (const rt::RosterAttribute &a : m_roster.attributes) {
        auto *item = new QListWidgetItem(a.name, m_attrList);
        item->setData(Qt::UserRole, a.key);
        item->setFlags(item->flags() | Qt::ItemIsEditable);
        if (!a.options.isEmpty())
            item->setToolTip(a.options.join(QStringLiteral(" / ")));
    }
}

void RosterEditor::rebuildTable() {
    const bool wasLoading = m_loading;
    const int previousColumns = m_table->columnCount();
    m_loading = true;
    m_table->clearContents();
    m_table->setRowCount(0);

    QStringList headers{QStringLiteral("ID"),     QStringLiteral("学号"),
                        QStringLiteral("编号"),   QStringLiteral("简写名"),
                        QStringLiteral("中文名"), QStringLiteral("小组")};
    for (const rt::RosterAttribute &a : m_roster.attributes)
        headers.append(a.name);
    // 末尾追加一个「新增归类组」列，点击表头即可新增。
    m_addColumn = ColFirstAttribute + m_roster.attributes.size();
    headers.append(QStringLiteral("＋ 新增归类组"));
    m_table->setColumnCount(headers.size());
    m_table->setHorizontalHeaderLabels(headers);
    m_table->setColumnHidden(ColId, true);
    m_table->horizontalHeader()->setSectionResizeMode(m_addColumn,
                                                      QHeaderView::ResizeToContents);

    for (const rt::RosterMember &m : m_roster.members) {
        const int row = m_table->rowCount();
        m_table->insertRow(row);

        auto *idItem = new QTableWidgetItem(m.id);
        idItem->setFlags(idItem->flags() & ~Qt::ItemIsEditable);
        idItem->setData(Qt::UserRole, m.id);
        idItem->setToolTip(m.id);
        m_table->setItem(row, ColId, idItem);

        m_table->setItem(row, ColStudentNo, new QTableWidgetItem(m.studentNo));
        m_table->setItem(row, ColNumber, new QTableWidgetItem(m.number));
        m_table->setItem(row, ColEnName, new QTableWidgetItem(m.enName));
        m_table->setItem(row, ColZhName, new QTableWidgetItem(m.zhName));
        m_table->setItem(row, ColGroup,
                         new QTableWidgetItem(rt::groupDisplayName(m.group)));

        for (int i = 0; i < m_roster.attributes.size(); ++i) {
            const rt::RosterAttribute &a = m_roster.attributes.at(i);
            m_table->setItem(row, ColFirstAttribute + i,
                             new QTableWidgetItem(m.attributes.value(a.key)));
        }
    }
    // 列宽按内容自适应（夹在 kMin/kMax 之间），避免「小组」之类的短内容列
    // 独占整行宽度、其它列又窄到看不清内容。只在列数变化（首次建表、增删
    // 归类组）时重算，之后保留用户拖动调整的结果。
    if (previousColumns != headers.size()) {
        m_table->resizeColumnsToContents();
        for (int i = 0; i < m_table->columnCount(); ++i) {
            if (i == ColId || i == m_addColumn)
                continue;
            m_table->setColumnWidth(
                i, qBound(kMinColumnWidth, m_table->columnWidth(i),
                          kMaxColumnWidth));
        }
    }
    m_table->updateGeometry();
    if (m_rowSpin)
        m_rowSpin->setValue(m_table->rowCount());
    m_loading = wasLoading;
}

void RosterEditor::ensureRowCount(int count) {
    const bool wasLoading = m_loading;
    m_loading = true;
    while (m_table->rowCount() < count) {
        rt::RosterMember m;
        m.id = rt::RosterStore::newMemberId(m_roster);
        m_roster.members.append(m);

        const int row = m_table->rowCount();
        m_table->insertRow(row);
        auto *idItem = new QTableWidgetItem(m.id);
        idItem->setData(Qt::UserRole, m.id);
        idItem->setFlags(idItem->flags() & ~Qt::ItemIsEditable);
        m_table->setItem(row, ColId, idItem);
        for (int col = ColStudentNo; col < ColFirstAttribute; ++col)
            m_table->setItem(row, col, new QTableWidgetItem());
        for (int i = 0; i < m_roster.attributes.size(); ++i)
            m_table->setItem(row, ColFirstAttribute + i, new QTableWidgetItem());
    }
    m_loading = wasLoading;
}

bool RosterEditor::rowIsEmpty(int row) const {
    for (int col = ColStudentNo; col < m_table->columnCount(); ++col) {
        if (m_table->isColumnHidden(col))
            continue;
        const QTableWidgetItem *item = m_table->item(row, col);
        if (item && !item->text().trimmed().isEmpty())
            return false;
    }
    return true;
}

void RosterEditor::appendTrailingEmptyRow() {
    if (m_table->rowCount() == 0) {
        ensureRowCount(1);
        return;
    }
    if (!rowIsEmpty(m_table->rowCount() - 1))
        ensureRowCount(m_table->rowCount() + 1);
}

void RosterEditor::removeEmptyRows() {
    const bool wasLoading = m_loading;
    m_loading = true;
    for (int row = m_table->rowCount() - 1; row >= 0; --row) {
        if (!rowIsEmpty(row))
            continue;
        const QString id = rowMemberId(row);
        if (!id.isEmpty()) {
            for (int i = m_roster.members.size() - 1; i >= 0; --i)
                if (m_roster.members.at(i).id == id) {
                    m_roster.members.removeAt(i);
                    break;
                }
        }
        m_table->removeRow(row);
    }
    m_loading = wasLoading;
}

QString RosterEditor::rowMemberId(int row) const {
    if (const QTableWidgetItem *idItem = m_table->item(row, ColId))
        return idItem->data(Qt::UserRole).toString();
    return QString();
}

// ---------------------------------------------------------------- 编辑模式

void RosterEditor::enterEditMode() {
    if (m_editMode)
        return;
    m_editMode = true;
    setTableEditable(true);
    appendTrailingEmptyRow();
    if (m_rowSpin)
        m_rowSpin->setValue(m_table->rowCount());
    updateModeUi();
    emit statusMessage(QStringLiteral("已进入编辑模式：表格可直接编辑，退出时统一校验。"));
    m_table->setFocus();
}

bool RosterEditor::exitEditMode() {
    if (!m_editMode)
        return true;
    commitTable();
    removeEmptyRows();
    ensureGroupsFromMembers();
    rebuildGroupList();

    QString error;
    if (!validateUniqueFields(&error)) {
        QMessageBox::warning(this, QStringLiteral("校验未通过"),
                             error + QStringLiteral("\n请修正后再次退出编辑。"));
        appendTrailingEmptyRow();
        return false;
    }

    m_editMode = false;
    m_dirty = true;
    setTableEditable(false);
    rebuildTable();
    updateModeUi();
    emit changed();
    emit statusMessage(QStringLiteral("已退出编辑并保存名单。"));
    return true;
}

void RosterEditor::onTableEdited(QTableWidgetItem *item) {
    if (m_loading || !item || !m_editMode)
        return;

    commitTable();
    if (item->column() == ColGroup)
        normalizeGroupCells();

    // 编辑到末行时自动追加一个空行。
    if (item->row() == m_table->rowCount() - 1)
        appendTrailingEmptyRow();
    if (m_rowSpin)
        m_rowSpin->setValue(m_table->rowCount());

    m_dirty = true;
    rebuildGroupMembers();
    if (item->column() == ColGroup)
        rebuildGroupList();
    emit changed();
}

void RosterEditor::commitTable() {
    if (!m_table)
        return;
    for (int row = 0; row < m_table->rowCount(); ++row) {
        const QString id = rowMemberId(row);
        if (id.isEmpty())
            continue;
        rt::RosterMember *m = rt::findMember(m_roster, id);
        if (!m)
            continue;
        if (const QTableWidgetItem *it = m_table->item(row, ColStudentNo))
            m->studentNo = it->text().trimmed();
        if (const QTableWidgetItem *it = m_table->item(row, ColNumber))
            m->number = it->text().trimmed();
        if (const QTableWidgetItem *it = m_table->item(row, ColEnName))
            m->enName = it->text().trimmed();
        if (const QTableWidgetItem *it = m_table->item(row, ColZhName))
            m->zhName = it->text().trimmed();
        if (const QTableWidgetItem *it = m_table->item(row, ColGroup))
            m->group = rt::normalizeGroupKey(it->text());
        for (int i = 0; i < m_roster.attributes.size(); ++i) {
            const QString key = m_roster.attributes.at(i).key;
            const QTableWidgetItem *it = m_table->item(row, ColFirstAttribute + i);
            const QString value = it ? it->text().trimmed() : QString();
            if (value.isEmpty())
                m->attributes.remove(key);
            else
                m->attributes.insert(key, value);
        }
    }
    ensureGroupsFromMembers();
}

void RosterEditor::normalizeGroupCells() {
    const bool wasLoading = m_loading;
    m_loading = true;
    for (int row = 0; row < m_table->rowCount(); ++row) {
        const QString id = rowMemberId(row);
        const rt::RosterMember *m = id.isEmpty() ? nullptr : rt::findMember(m_roster, id);
        if (!m)
            continue;
        if (QTableWidgetItem *item = m_table->item(row, ColGroup)) {
            const QString display = rt::groupDisplayName(m->group);
            if (item->text() != display)
                item->setText(display);
        }
    }
    m_loading = wasLoading;
}

bool RosterEditor::validateUniqueFields(QString *error) const {
    auto validate = [&](const auto &getter, const QString &label, bool numeric) -> bool {
        QSet<QString> seen;
        for (const rt::RosterMember &m : m_roster.members) {
            const QString value = getter(m).trimmed();
            if (value.isEmpty())
                continue;
            if (numeric && !rt::isDigits(value)) {
                if (error)
                    *error = QStringLiteral("%1「%2」必须是数字。").arg(label, value);
                return false;
            }
            if (seen.contains(value)) {
                if (error)
                    *error = QStringLiteral("%1「%2」重复，必须唯一。").arg(label, value);
                return false;
            }
            seen.insert(value);
        }
        return true;
    };

    return validate([](const rt::RosterMember &m) { return m.studentNo; },
                    QStringLiteral("学号"), true) &&
           validate([](const rt::RosterMember &m) { return m.number; },
                    QStringLiteral("编号"), true) &&
           validate([](const rt::RosterMember &m) { return m.enName; },
                    QStringLiteral("简写名"), false);
}

// ---------------------------------------------------------------- 剪贴板

void RosterEditor::copySelection(bool cut) {
    if (m_loading)
        return;
    QModelIndexList indexes = m_table->selectionModel()->selectedIndexes();
    int minRow = 0, maxRow = 0, minCol = 0, maxCol = 0;
    if (indexes.isEmpty()) {
        const int r = m_table->currentRow();
        const int c = m_table->currentColumn();
        if (r < 0 || c < 0)
            return;
        minRow = maxRow = r;
        minCol = maxCol = c;
    } else {
        minRow = indexes.first().row();
        maxRow = minRow;
        minCol = indexes.first().column();
        maxCol = minCol;
        for (const QModelIndex &index : indexes) {
            minRow = qMin(minRow, index.row());
            maxRow = qMax(maxRow, index.row());
            minCol = qMin(minCol, index.column());
            maxCol = qMax(maxCol, index.column());
        }
    }

    QStringList lines;
    for (int r = minRow; r <= maxRow; ++r) {
        QStringList fields;
        for (int c = minCol; c <= maxCol; ++c) {
            if (m_table->isColumnHidden(c) || c == m_addColumn)
                continue;
            const QTableWidgetItem *item = m_table->item(r, c);
            fields.append(item ? item->text() : QString());
        }
        lines.append(fields.join(QLatin1Char('\t')));
    }
    QApplication::clipboard()->setText(lines.join(QLatin1Char('\n')));
    emit statusMessage(cut ? QStringLiteral("已剪切选中单元格")
                           : QStringLiteral("已复制选中单元格"));
    if (cut)
        clearSelectedCells();
}

void RosterEditor::clearSelectedCells() {
    if (m_loading || !m_editMode)
        return;
    QModelIndexList indexes = m_table->selectionModel()->selectedIndexes();
    if (indexes.isEmpty()) {
        const int r = m_table->currentRow();
        const int c = m_table->currentColumn();
        if (r >= 0 && c >= 0)
            if (QTableWidgetItem *item = m_table->item(r, c))
                if (!m_table->isColumnHidden(c))
                    item->setText(QString());
    } else {
        m_loading = true;
        for (const QModelIndex &index : indexes) {
            if (m_table->isColumnHidden(index.column()))
                continue;
            if (QTableWidgetItem *item = m_table->item(index.row(), index.column()))
                item->setText(QString());
        }
        m_loading = false;
    }
    commitTable();
    m_dirty = true;
    rebuildGroupMembers();
    emit changed();
}

void RosterEditor::pasteFromClipboard() {
    if (m_loading)
        return;
    if (!m_editMode) {
        emit statusMessage(QStringLiteral("请先进入编辑模式再粘贴。"));
        return;
    }
    const QString text = QApplication::clipboard()->text();
    if (text.isEmpty())
        return;

    QStringList lines =
        text.split(QRegularExpression(QStringLiteral("\\r\\n|\\n|\\r")));
    while (!lines.isEmpty() && lines.last().isEmpty())
        lines.removeLast();
    if (lines.isEmpty())
        return;

    QList<int> visibleCols;
    for (int c = ColStudentNo; c < m_table->columnCount(); ++c)
        if (!m_table->isColumnHidden(c) && c != m_addColumn)
            visibleCols.append(c);
    if (visibleCols.isEmpty())
        return;

    int startRow = m_table->currentRow();
    if (startRow < 0)
        startRow = 0;
    int startVisible = visibleCols.indexOf(m_table->currentColumn());
    if (startVisible < 0)
        startVisible = 0;

    ensureRowCount(startRow + lines.size());

    m_loading = true;
    for (int r = 0; r < lines.size(); ++r) {
        const QStringList fields = lines.at(r).split(QLatin1Char('\t'));
        for (int c = 0; c < fields.size(); ++c) {
            const int col = visibleCols.value(startVisible + c, -1);
            if (col < 0)
                break;
            const int row = startRow + r;
            QTableWidgetItem *item = m_table->item(row, col);
            if (!item) {
                item = new QTableWidgetItem;
                m_table->setItem(row, col, item);
            }
            item->setText(fields.at(c).trimmed());
        }
    }
    m_loading = false;

    commitTable();
    normalizeGroupCells();
    appendTrailingEmptyRow();
    m_dirty = true;
    rebuildGroupList();
    rebuildGroupMembers();
    emit changed();
    emit statusMessage(QStringLiteral("已粘贴 %1 行").arg(lines.size()));
}

bool RosterEditor::eventFilter(QObject *watched, QEvent *event) {
    if (watched == m_table && event->type() == QEvent::KeyPress) {
        auto *keyEvent = static_cast<QKeyEvent *>(event);
        if (keyEvent->matches(QKeySequence::Copy)) {
            copySelection(false);
            return true;
        }
        if (keyEvent->matches(QKeySequence::Cut)) {
            if (m_editMode)
                copySelection(true);
            return true;
        }
        if (keyEvent->matches(QKeySequence::Paste)) {
            pasteFromClipboard();
            return true;
        }
        if (keyEvent->key() == Qt::Key_Delete || keyEvent->key() == Qt::Key_Backspace) {
            if (m_editMode) {
                const QList<int> rows = selectedWholeRows();
                if (!rows.isEmpty()) {
                    deleteRows(rows);
                    return true;
                }
            }
            clearSelectedCells();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

// ---------------------------------------------------------------- 归类组

void RosterEditor::onAddAttribute() {
    bool ok = false;
    const QString name = QInputDialog::getText(this, QStringLiteral("添加归类组"),
                                               QStringLiteral("名称（如 性别 / 是否团员）"),
                                               QLineEdit::Normal, QString(), &ok)
                             .trimmed();
    if (!ok || name.isEmpty())
        return;
    if (rt::findAttributeByName(m_roster, name)) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("该归类组已存在。"));
        return;
    }
    const QString raw = QInputDialog::getText(
        this, QStringLiteral("可选值"),
        QStringLiteral("用逗号分隔（留空表示可自由填写）"), QLineEdit::Normal,
        QString(), &ok);
    if (!ok)
        return;
    QStringList options;
    for (const QString &part :
         raw.split(QRegularExpression(QStringLiteral("[,，、]")), Qt::SkipEmptyParts))
        if (!part.trimmed().isEmpty())
            options.append(part.trimmed());

    rt::ensureAttribute(m_roster, name, options);
    rebuildAttributeList();
    rebuildTable();
    if (m_editMode) {
        setTableEditable(true);
        appendTrailingEmptyRow();
    }
    m_dirty = true;
    emit changed();
    emit attributesChanged(m_roster.attributes);
}

void RosterEditor::onAttributeRenamed(QListWidgetItem *item) {
    if (!item)
        return;
    const QString key = item->data(Qt::UserRole).toString();

    QString oldName;
    for (const rt::RosterAttribute &a : m_roster.attributes)
        if (a.key == key)
            oldName = a.name;

    const QString name = item->text().trimmed();
    // 空名称或与其它归类组重名：直接恢复原名，不弹窗打断就地编辑。
    bool duplicate = false;
    for (const rt::RosterAttribute &a : m_roster.attributes)
        if (a.key != key && a.name == name)
            duplicate = true;
    if (name.isEmpty() || duplicate) {
        const QSignalBlocker blocker(m_attrList);
        item->setText(oldName);
        return;
    }
    if (name == oldName)
        return;

    for (rt::RosterAttribute &a : m_roster.attributes) {
        if (a.key != key)
            continue;
        a.name = name;
        a.key = name;
        break;
    }
    // 成员取值按旧键存放，改名后一并迁移。
    for (rt::RosterMember &m : m_roster.members) {
        const QString value = m.attributes.take(key);
        if (!value.isEmpty())
            m.attributes.insert(name, value);
    }
    rebuildAttributeList();
    rebuildTable();
    if (m_editMode) {
        setTableEditable(true);
        appendTrailingEmptyRow();
    }
    m_dirty = true;
    emit changed();
    emit attributesChanged(m_roster.attributes);
}

void RosterEditor::onRemoveAttribute() {
    QListWidgetItem *item = m_attrList->currentItem();
    if (!item) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("请先选中一个归类组。"));
        return;
    }
    const QString key = item->data(Qt::UserRole).toString();
    if (QMessageBox::question(this, QStringLiteral("确认"),
                              QStringLiteral("删除该归类组及其所有成员取值？")) !=
        QMessageBox::Yes)
        return;
    for (int i = m_roster.attributes.size() - 1; i >= 0; --i)
        if (m_roster.attributes.at(i).key == key)
            m_roster.attributes.removeAt(i);
    for (rt::RosterMember &m : m_roster.members)
        m.attributes.remove(key);
    rebuildAttributeList();
    rebuildTable();
    if (m_editMode) {
        setTableEditable(true);
        appendTrailingEmptyRow();
    }
    m_dirty = true;
    emit changed();
    emit attributesChanged(m_roster.attributes);
}

// ---------------------------------------------------------------- 小组

void RosterEditor::appendGroup(const QString &key) {
    if (key.isEmpty())
        return;
    if (!m_roster.groups.contains(key))
        m_roster.groups.append(key);
}

void RosterEditor::ensureGroupsFromMembers() {
    QStringList normalized;
    for (const QString &raw : std::as_const(m_roster.groups)) {
        const QString key = rt::normalizeGroupKey(raw);
        if (!key.isEmpty() && !normalized.contains(key))
            normalized.append(key);
    }
    for (rt::RosterMember &m : m_roster.members) {
        m.group = rt::normalizeGroupKey(m.group);
        if (!m.group.isEmpty() && !normalized.contains(m.group))
            normalized.append(m.group);
    }
    std::sort(normalized.begin(), normalized.end(),
              [](const QString &a, const QString &b) {
                  return groupSortValue(a, b) < 0;
              });
    m_roster.groups = normalized;
}

QString RosterEditor::currentGroupKey() const {
    if (QListWidgetItem *item = m_groupList->currentItem())
        return item->data(Qt::UserRole).toString();
    return QString();
}

void RosterEditor::rebuildGroupList() {
    if (!m_groupList)
        return;
    const QString keep = currentGroupKey();
    m_loading = true;
    m_groupList->clear();
    for (const QString &key : std::as_const(m_roster.groups)) {
        auto *item = new QListWidgetItem(rt::groupDisplayName(key), m_groupList);
        item->setData(Qt::UserRole, key);
        item->setFlags(item->flags() | Qt::ItemIsEditable);
    }
    int row = 0;
    for (int i = 0; i < m_groupList->count(); ++i)
        if (m_groupList->item(i)->data(Qt::UserRole).toString() == keep) {
            row = i;
            break;
        }
    if (m_groupList->count() > 0)
        m_groupList->setCurrentRow(row);
    m_loading = false;
    onGroupSelected();
}

void RosterEditor::rebuildGroupMembers() {
    if (!m_unassigned || !m_assigned)
        return;
    const QString key = currentGroupKey();

    QStringList selUnassigned;
    for (QListWidgetItem *it : m_unassigned->selectedItems())
        selUnassigned << it->data(Qt::UserRole).toString();
    QStringList selAssigned;
    for (QListWidgetItem *it : m_assigned->selectedItems())
        selAssigned << it->data(Qt::UserRole).toString();

    m_unassigned->clear();
    m_assigned->clear();
    for (const rt::RosterMember &m : std::as_const(m_roster.members)) {
        const QString name = rt::memberDisplayName(m);
        if (name.isEmpty())
            continue;
        auto *item = new QListWidgetItem(name);
        item->setData(Qt::UserRole, m.id);
        if (!key.isEmpty() && m.group == key)
            m_assigned->addItem(item);
        else if (m.group.isEmpty())
            m_unassigned->addItem(item);
    }
    for (int i = 0; i < m_unassigned->count(); ++i)
        if (selUnassigned.contains(m_unassigned->item(i)->data(Qt::UserRole).toString()))
            m_unassigned->item(i)->setSelected(true);
    for (int i = 0; i < m_assigned->count(); ++i)
        if (selAssigned.contains(m_assigned->item(i)->data(Qt::UserRole).toString()))
            m_assigned->item(i)->setSelected(true);
}

void RosterEditor::onGroupSelected() {
    if (m_loading || !m_groupList)
        return;
    rebuildGroupMembers();
}

void RosterEditor::onGroupItemChanged(QListWidgetItem *item) {
    if (m_loading || !item)
        return;
    const QString id = item->data(Qt::UserRole).toString();
    const QString text = item->text().trimmed();
    if (id.isEmpty())
        return;
    const QString newKey = rt::normalizeGroupKey(text);
    // 名称未变化或为空：恢复规范展示名。
    if (newKey.isEmpty() || newKey == id) {
        const bool wasLoading = m_loading;
        m_loading = true;
        item->setText(rt::groupDisplayName(id));
        m_loading = wasLoading;
        return;
    }
    if (m_roster.groups.contains(newKey)) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("已存在同名小组「%1」。")
                                     .arg(rt::groupDisplayName(newKey)));
        const bool wasLoading = m_loading;
        m_loading = true;
        item->setText(rt::groupDisplayName(id));
        m_loading = wasLoading;
        return;
    }
    const int idx = m_roster.groups.indexOf(id);
    if (idx >= 0)
        m_roster.groups[idx] = newKey;
    for (rt::RosterMember &m : m_roster.members)
        if (m.group == id)
            m.group = newKey;
    ensureGroupsFromMembers();
    m_dirty = true;
    rebuildTable();
    if (m_editMode) {
        setTableEditable(true);
        appendTrailingEmptyRow();
    }
    rebuildGroupList();
    rebuildGroupMembers();
    emit changed();
}

void RosterEditor::onAddGroup() {
    int maxN = 0;
    for (const QString &key : std::as_const(m_roster.groups)) {
        bool ok = false;
        const int n = key.toInt(&ok);
        if (ok)
            maxN = qMax(maxN, n);
    }
    const QString newKey = QString::number(maxN + 1);
    appendGroup(newKey);
    ensureGroupsFromMembers();
    m_dirty = true;
    rebuildTable();
    if (m_editMode) {
        setTableEditable(true);
        appendTrailingEmptyRow();
    }
    rebuildGroupList();
    for (int i = 0; i < m_groupList->count(); ++i)
        if (m_groupList->item(i)->data(Qt::UserRole).toString() == newKey) {
            m_groupList->setCurrentRow(i);
            break;
        }
    emit changed();
}

void RosterEditor::onRemoveGroup() {
    const QString key = currentGroupKey();
    if (key.isEmpty())
        return;
    if (QMessageBox::question(
            this, QStringLiteral("确认"),
            QStringLiteral("删除小组「%1」？（成员将变为未分组）")
                .arg(rt::groupDisplayName(key))) != QMessageBox::Yes)
        return;
    m_roster.groups.removeAll(key);
    for (rt::RosterMember &m : m_roster.members)
        if (m.group == key)
            m.group.clear();
    m_dirty = true;
    rebuildTable();
    if (m_editMode) {
        setTableEditable(true);
        appendTrailingEmptyRow();
    }
    rebuildGroupList();
    emit changed();
}

void RosterEditor::onAssignDoubleClick(QListWidgetItem *item) {
    const QString key = currentGroupKey();
    if (key.isEmpty() || !item)
        return;
    const QStringList ids = doubleClickIds(m_unassigned, item);
    for (const QString &id : ids)
        if (rt::RosterMember *m = rt::findMember(m_roster, id))
            m->group = key;
    m_dirty = true;
    rebuildTable();
    if (m_editMode) {
        setTableEditable(true);
        appendTrailingEmptyRow();
    }
    rebuildGroupMembers();
    emit changed();
}

void RosterEditor::onUnassignDoubleClick(QListWidgetItem *item) {
    if (!item)
        return;
    const QStringList ids = doubleClickIds(m_assigned, item);
    for (const QString &id : ids)
        if (rt::RosterMember *m = rt::findMember(m_roster, id))
            m->group.clear();
    m_dirty = true;
    rebuildTable();
    if (m_editMode) {
        setTableEditable(true);
        appendTrailingEmptyRow();
    }
    rebuildGroupMembers();
    emit changed();
}

void RosterEditor::onAutoSplitGroups() {
    // 去掉空行后再均分，避免把空行计入成员。
    commitTable();
    removeEmptyRows();
    if (m_roster.groups.isEmpty() || m_roster.members.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("请先准备小组与成员名单。"));
        return;
    }
    const int n = m_roster.groups.size();
    int k = 0;
    for (rt::RosterMember &m : m_roster.members) {
        m.group = m_roster.groups.at(k % n);
        ++k;
    }
    m_dirty = true;
    rebuildTable();
    if (m_editMode) {
        setTableEditable(true);
        appendTrailingEmptyRow();
    }
    rebuildGroupMembers();
    emit changed();
}

// ---------------------------------------------------------------- 成员增删

void RosterEditor::onDeleteSelectedRows() {
    if (!m_editMode) {
        emit statusMessage(QStringLiteral("请先进入编辑模式再删除行。"));
        return;
    }
    QList<int> targets;
    for (const QModelIndex &index : m_table->selectionModel()->selectedIndexes())
        targets << index.row();
    if (targets.isEmpty() && m_table->currentRow() >= 0)
        targets << m_table->currentRow();
    std::sort(targets.begin(), targets.end());
    targets.erase(std::unique(targets.begin(), targets.end()), targets.end());
    deleteRows(targets);
}

QList<int> RosterEditor::selectedWholeRows() const {
    QList<int> rows;
    const QModelIndexList indexes = m_table->selectionModel()->selectedIndexes();
    if (indexes.isEmpty())
        return rows;
    int visibleCols = 0;
    for (int c = 0; c < m_table->columnCount(); ++c)
        if (!m_table->isColumnHidden(c))
            ++visibleCols;
    if (visibleCols <= 0)
        return rows;
    QHash<int, int> counts;
    for (const QModelIndex &index : indexes)
        if (!m_table->isColumnHidden(index.column()))
            ++counts[index.row()];
    for (auto it = counts.constBegin(); it != counts.constEnd(); ++it)
        if (it.value() >= visibleCols)
            rows << it.key();
    std::sort(rows.begin(), rows.end());
    return rows;
}

void RosterEditor::deleteRows(const QList<int> &rows) {
    if (rows.isEmpty())
        return;
    for (int i = rows.size() - 1; i >= 0; --i) {
        const int row = rows.at(i);
        if (row < 0 || row >= m_table->rowCount())
            continue;
        const QString id = rowMemberId(row);
        if (!id.isEmpty())
            for (int k = m_roster.members.size() - 1; k >= 0; --k)
                if (m_roster.members.at(k).id == id) {
                    m_roster.members.removeAt(k);
                    break;
                }
        m_table->removeRow(row);
    }
    m_dirty = true;
    if (m_editMode)
        appendTrailingEmptyRow();
    if (m_rowSpin)
        m_rowSpin->setValue(m_table->rowCount());
    rebuildGroupMembers();
    emit changed();
}

void RosterEditor::onInsertRow() {
    if (!m_editMode) {
        emit statusMessage(QStringLiteral("请先进入编辑模式再插入行。"));
        return;
    }
    commitTable();
    int row = m_table->currentRow();
    if (row < 0 || row > m_table->rowCount())
        row = m_table->rowCount();

    rt::RosterMember member;
    member.id = rt::RosterStore::newMemberId(m_roster);
    m_roster.members.insert(row, member);

    const bool wasLoading = m_loading;
    m_loading = true;
    m_table->insertRow(row);
    auto *idItem = new QTableWidgetItem(member.id);
    idItem->setData(Qt::UserRole, member.id);
    idItem->setFlags(idItem->flags() & ~Qt::ItemIsEditable);
    m_table->setItem(row, ColId, idItem);
    for (int col = ColStudentNo; col < ColFirstAttribute; ++col)
        m_table->setItem(row, col, new QTableWidgetItem());
    for (int i = 0; i < m_roster.attributes.size(); ++i)
        m_table->setItem(row, ColFirstAttribute + i, new QTableWidgetItem());
    m_loading = wasLoading;

    m_table->setCurrentCell(row, ColStudentNo);
    m_dirty = true;
    if (m_rowSpin)
        m_rowSpin->setValue(m_table->rowCount());
    rebuildGroupMembers();
    emit changed();
    emit statusMessage(QStringLiteral("已在第 %1 行插入空行").arg(row + 1));
}

void RosterEditor::onClearMembers() {
    if (!m_editMode) {
        emit statusMessage(QStringLiteral("请先进入编辑模式再清空名单。"));
        return;
    }
    if (QMessageBox::question(this, QStringLiteral("确认"),
                              QStringLiteral("清空全部名单成员？")) != QMessageBox::Yes)
        return;
    m_roster.members.clear();
    m_dirty = true;
    rebuildTable();
    appendTrailingEmptyRow();
    rebuildGroupMembers();
    emit changed();
}

void RosterEditor::onGenerateInitials() {
    if (!m_editMode) {
        emit statusMessage(QStringLiteral("请先进入编辑模式再自动生成简写。"));
        return;
    }
    if (!m_table)
        return;

    QSet<QString> used;
    for (int row = 0; row < m_table->rowCount(); ++row) {
        if (const QTableWidgetItem *item = m_table->item(row, ColEnName)) {
            const QString en = item->text().trimmed();
            if (!en.isEmpty())
                used.insert(en.toLower());
        }
    }

    m_loading = true;
    int generated = 0;
    int skipped = 0;
    for (int row = 0; row < m_table->rowCount(); ++row) {
        const QTableWidgetItem *zhItem = m_table->item(row, ColZhName);
        const QTableWidgetItem *enItem = m_table->item(row, ColEnName);
        const QString zh = zhItem ? zhItem->text().trimmed() : QString();
        const QString en = enItem ? enItem->text().trimmed() : QString();
        if (zh.isEmpty() || !en.isEmpty())
            continue;
        const QString base = pinyinInitials(zh);
        if (base.isEmpty()) {
            ++skipped;
            continue;
        }
        QString candidate = base;
        int suffix = 2;
        while (used.contains(candidate.toLower()))
            candidate = base + QString::number(suffix++);
        used.insert(candidate.toLower());

        QTableWidgetItem *item = m_table->item(row, ColEnName);
        if (!item) {
            item = new QTableWidgetItem;
            m_table->setItem(row, ColEnName, item);
        }
        item->setText(candidate);
        ++generated;
    }
    m_loading = false;

    if (generated <= 0) {
        QString message = QStringLiteral("没有需要自动生成简写的行。");
        if (skipped > 0)
            message += QStringLiteral(" 另有 %1 行因中文名无法生成拼音首字母被跳过。")
                           .arg(skipped);
        emit statusMessage(message);
        return;
    }
    commitTable();
    m_dirty = true;
    rebuildGroupMembers();
    emit changed();
    QString message = QStringLiteral("已自动生成 %1 个简写名。").arg(generated);
    if (skipped > 0)
        message += QStringLiteral(" 另有 %1 行因中文名无法生成拼音首字母被跳过。")
                       .arg(skipped);
    emit statusMessage(message);
}

void RosterEditor::onApplyRowCount() {
    if (!m_editMode) {
        emit statusMessage(QStringLiteral("请先进入编辑模式再调整行数。"));
        return;
    }
    const int target = m_rowSpin->value();
    const int current = m_table->rowCount();
    if (target == current)
        return;

    if (target > current) {
        ensureRowCount(target);
    } else {
        // 缩短：从末尾删除，避免误删有效数据前先确认。
        bool hasData = false;
        for (int row = target; row < current; ++row)
            if (!rowIsEmpty(row)) {
                hasData = true;
                break;
            }
        if (hasData &&
            QMessageBox::question(
                this, QStringLiteral("确认"),
                QStringLiteral("将删除末尾 %1 行，其中包含已有数据，是否继续？")
                    .arg(current - target)) != QMessageBox::Yes)
            return;
        for (int row = current - 1; row >= target; --row) {
            const QString id = rowMemberId(row);
            if (!id.isEmpty())
                for (int i = m_roster.members.size() - 1; i >= 0; --i)
                    if (m_roster.members.at(i).id == id) {
                        m_roster.members.removeAt(i);
                        break;
                    }
            m_table->removeRow(row);
        }
    }

    m_rowSpin->setValue(m_table->rowCount());
    m_dirty = true;
    rebuildGroupMembers();
    emit changed();
    emit statusMessage(QStringLiteral("表格已设置为 %1 行").arg(m_table->rowCount()));
}

// ---------------------------------------------------------------- 导入合并

void RosterEditor::mergeImported(const rt::Roster &incoming) {
    for (const rt::RosterAttribute &a : incoming.attributes) {
        if (!rt::findAttributeByName(m_roster, a.name))
            m_roster.attributes.append(a);
    }
    for (const QString &raw : incoming.groups) {
        const QString key = rt::normalizeGroupKey(raw);
        if (!key.isEmpty())
            appendGroup(key);
    }
    for (rt::RosterMember source : incoming.members) {
        source.group = rt::normalizeGroupKey(source.group);
        if (!source.group.isEmpty())
            appendGroup(source.group);
        rt::RosterMember *target = nullptr;
        if (!source.id.isEmpty())
            target = rt::findMember(m_roster, source.id);
        if (!target) {
            if (source.id.isEmpty())
                source.id = rt::RosterStore::newMemberId(m_roster);
            m_roster.members.append(source);
        } else {
            *target = source;
        }
    }
    ensureGroupsFromMembers();
    rebuildAttributeList();
    rebuildTable();
    if (m_editMode) {
        setTableEditable(true);
        appendTrailingEmptyRow();
    }
    rebuildGroupList();
    rebuildGroupMembers();
    m_dirty = true;
    emit changed();
    // 导入可能带来新的归类组类型，同样要同步到其它名单。
    emit attributesChanged(m_roster.attributes);
}
