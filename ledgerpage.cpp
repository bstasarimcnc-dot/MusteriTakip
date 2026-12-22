#include "ledgerpage.h"

#include <QDate>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSqlError>
#include <QSqlQuery>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {
const int E_DATE = 0, E_JOB = 1, E_UNIT = 2, E_PRICE = 3, E_QTY = 4, E_TOTAL = 5,
          E_DESC = 6, E_COLOR = 7, E_SKIP = 8;
const int P_DATE = 0, P_AMOUNT = 1, P_DESC = 2, P_SKIP = 3;

const char *kSkipTip = "İşaretlenirse bu satır Aylık Görünüm hesabına katılmaz.\n"
                       "Cari sayfadaki toplam ve bakiye değişmez.";

// 0 = beyaz (standart), 1-3 = göz yormayan pastel tonlar
const QStringList kRowColors = {"#FFFFFF", "#DDF1DE", "#FFF3C9", "#D9E8F8"};

QString today() { return QDate::currentDate().toString("dd.MM.yyyy"); }
QString money(double v) { return formatMoney(v) + " TL"; }
QString cell(QTableWidget *t, int r, int c)
{
    auto *it = t->item(r, c);
    return it ? it->text() : QString();
}
const QAbstractItemView::EditTriggers kEditOn = QAbstractItemView::DoubleClicked
                                              | QAbstractItemView::EditKeyPressed
                                              | QAbstractItemView::AnyKeyPressed;
} // namespace

LedgerPage::LedgerPage(int ledgerId, const QString &t, bool c, QWidget *parent)
    : QWidget(parent), title(t), closed(c), m_id(ledgerId)
{
    auto *lay = new QVBoxLayout(this);

    banner = new QLabel("Bu cari sayfası KAPALI. Düzenlemek için üstteki "
                        "\"Sayfayı Yeniden Aç\" düğmesini kullanın.");
    banner->setStyleSheet("background:#fdebd0; color:#7e5109; padding:6px; border-radius:4px;");
    banner->hide();
    lay->addWidget(banner);

    // --- İş kalemleri tablosu
    table = new QTableWidget(0, 9);
    table->setHorizontalHeaderLabels({"İşlem Tarihi", "Yapılan İşin Cinsi", "Birimi",
                                      "Birim Fiyatı", "Miktarı", "Toplam Tutar", "Açıklama",
                                      "Renk", "Aylığa\nKatma"});
    table->horizontalHeaderItem(E_SKIP)->setToolTip(kSkipTip);
    table->setAlternatingRowColors(false); // standart satırlar beyaz
    table->horizontalHeader()->setSectionResizeMode(E_DESC, QHeaderView::Stretch);
    table->setColumnWidth(E_DATE, 100);
    table->setColumnWidth(E_JOB, 220);
    table->setColumnWidth(E_UNIT, 80);
    table->setColumnWidth(E_PRICE, 100);
    table->setColumnWidth(E_QTY, 90);
    table->setColumnWidth(E_TOTAL, 110);
    table->setColumnWidth(E_COLOR, 60);
    table->setColumnWidth(E_SKIP, 75);
    table->setItemDelegateForColumn(E_DATE, new DateDelegate(table));
    table->setItemDelegateForColumn(E_PRICE, new NumberDelegate(table));
    table->setItemDelegateForColumn(E_QTY, new NumberDelegate(table));
    lay->addWidget(table, 3);

    deleteEntryBtn = new QPushButton("Seçili İş Satırını Sil");
    auto *r1 = new QHBoxLayout;
    r1->addStretch();
    r1->addWidget(deleteEntryBtn);
    lay->addLayout(r1);

    // --- Alt kısım: ödemeler + hesap özeti
    auto *payBox = new QGroupBox("Alınan Ödemeler");
    auto *pv = new QVBoxLayout(payBox);
    payTable = new QTableWidget(0, 4);
    payTable->setHorizontalHeaderLabels({"Ödeme Tarihi", "Alınan Tutar", "Açıklama",
                                         "Aylığa\nKatma"});
    payTable->horizontalHeaderItem(P_SKIP)->setToolTip(kSkipTip);
    payTable->setAlternatingRowColors(true);
    payTable->horizontalHeader()->setSectionResizeMode(P_DESC, QHeaderView::Stretch);
    payTable->setColumnWidth(P_SKIP, 75);
    payTable->setColumnWidth(P_DATE, 110);
    payTable->setColumnWidth(P_AMOUNT, 110);
    payTable->setItemDelegateForColumn(P_DATE, new DateDelegate(payTable));
    payTable->setItemDelegateForColumn(P_AMOUNT, new NumberDelegate(payTable));
    pv->addWidget(payTable);
    deletePayBtn = new QPushButton("Seçili Ödemeyi Sil");
    auto *r2 = new QHBoxLayout;
    r2->addStretch();
    r2->addWidget(deletePayBtn);
    pv->addLayout(r2);

    auto *sumBox = new QGroupBox("Hesap Özeti");
    auto *form = new QFormLayout(sumBox);
    kdvRate = new QDoubleSpinBox;
    kdvRate->setRange(0, 100);
    kdvRate->setSuffix(" %");
    kdvRate->setLocale(trLocale()); // 20,00 %
    totalLabel = new QLabel;
    kdvLabel = new QLabel;
    grandLabel = new QLabel;
    paidLabel = new QLabel;
    remainLabel = new QLabel;
    QFont bold = font();
    bold.setBold(true);
    totalLabel->setFont(bold);
    grandLabel->setFont(bold);
    form->addRow("Toplam Tutar:", totalLabel);
    form->addRow("KDV Oranı:", kdvRate);
    form->addRow("KDV Tutarı:", kdvLabel);
    form->addRow("KDV Dahil Toplam:", grandLabel);
    form->addRow("Alınan Ödemeler:", paidLabel);
    form->addRow("Kalan Bakiye:", remainLabel);

    auto *bottom = new QHBoxLayout;
    bottom->addWidget(payBox, 3);
    bottom->addWidget(sumBox, 2);
    lay->addLayout(bottom, 2);

    QSqlQuery q;
    q.prepare("SELECT kdv_rate FROM ledgers WHERE id = ?");
    q.addBindValue(m_id);
    q.exec();
    kdvRate->setValue(q.next() ? q.value(0).toDouble() : 20.0);

    connect(table, &QTableWidget::cellChanged, this, &LedgerPage::entryChanged);
    connect(payTable, &QTableWidget::cellChanged, this, &LedgerPage::payChanged);
    connect(deleteEntryBtn, &QPushButton::clicked, this, &LedgerPage::deleteEntry);
    connect(deletePayBtn, &QPushButton::clicked, this, &LedgerPage::deletePayment);
    connect(kdvRate, &QDoubleSpinBox::valueChanged, this, &LedgerPage::kdvChanged);

    loadData();
    setReadOnly(closed);
}

void LedgerPage::setReadOnly(bool ro)
{
    closed = ro;
    banner->setVisible(ro);
    table->setEditTriggers(ro ? QAbstractItemView::NoEditTriggers : kEditOn);
    payTable->setEditTriggers(ro ? QAbstractItemView::NoEditTriggers : kEditOn);
    deleteEntryBtn->setEnabled(!ro);
    deletePayBtn->setEnabled(!ro);
    kdvRate->setEnabled(!ro);
    for (int r = 0; r < table->rowCount(); ++r)
        if (auto *w = table->cellWidget(r, E_COLOR)) w->setEnabled(!ro);

    // Kapalı sayfada "Aylığa Katma" kutuları da kilitlenir
    const bool prev = loading;
    loading = true;
    auto lock = [&](QTableWidget *t, int col) {
        for (int r = 0; r < t->rowCount(); ++r) {
            auto *f = t->item(r, 0);
            auto *ck = t->item(r, col);
            if (!f || !ck || f->data(Qt::UserRole).toInt() == 0) continue;
            ck->setFlags(ro ? (ck->flags() & ~Qt::ItemIsUserCheckable)
                            : (ck->flags() | Qt::ItemIsUserCheckable));
        }
    };
    lock(table, E_SKIP);
    lock(payTable, P_SKIP);
    loading = prev;
}

// ------------------------------------------------------------ Satır renkleri
void LedgerPage::applyRowColor(int row, int colorIdx)
{
    const bool prev = loading;
    loading = true; // arka plan değişimi kayıt tetiklemesin
    colorIdx = qBound(0, colorIdx, int(kRowColors.size()) - 1);
    if (auto *first = table->item(row, 0)) first->setData(Qt::UserRole + 1, colorIdx);
    for (int c = 0; c <= E_SKIP; ++c) {
        if (auto *it = table->item(row, c)) {
            it->setBackground(QColor(kRowColors[colorIdx]));
            it->setForeground(QColor(Qt::black));
        }
    }
    loading = prev;
}

void LedgerPage::addColorButton(int row)
{
    auto *b = new QPushButton("Renk");
    b->setToolTip("Satır rengini değiştir (beyaz → yeşil → sarı → mavi → beyaz)");
    b->setEnabled(!closed);
    connect(b, &QPushButton::clicked, this, [this, b]() {
        int r = table->indexAt(b->pos()).row();
        if (r < 0) return;
        auto *first = table->item(r, 0);
        int id = first->data(Qt::UserRole).toInt();
        if (id == 0) return;
        int next = (first->data(Qt::UserRole + 1).toInt() + 1) % int(kRowColors.size());
        QSqlQuery q;
        q.prepare("UPDATE entries SET color = ? WHERE id = ?");
        q.addBindValue(next);
        q.addBindValue(id);
        q.exec();
        applyRowColor(r, next);
    });
    table->setCellWidget(row, E_COLOR, b);
}

// ------------------------------------------------------------ Satır ekleme
void LedgerPage::appendEntryRow(int id, const QString &date, const QString &job,
                                const QString &unit, const QString &price,
                                const QString &qty, const QString &desc, int color, bool skip)
{
    int r = table->rowCount();
    table->insertRow(r);
    const QStringList vals = {date, job, unit, price, qty, "", desc, "", ""};
    for (int c = 0; c < 9; ++c) {
        auto *it = new QTableWidgetItem(vals[c]);
        if (c == E_PRICE || c == E_QTY || c == E_TOTAL)
            it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        if (c == E_TOTAL || c == E_COLOR) it->setFlags(it->flags() & ~Qt::ItemIsEditable);
        if (c == E_SKIP) // Qt varsayılan olarak işaretlenebilir açar; kaydedilmemiş satırda kapat
            it->setFlags(it->flags() & ~(Qt::ItemIsEditable | Qt::ItemIsUserCheckable));
        if (c == E_SKIP && id != 0) {
            it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
            it->setCheckState(skip ? Qt::Checked : Qt::Unchecked);
        }
        table->setItem(r, c, it);
    }
    table->item(r, 0)->setData(Qt::UserRole, id);
    if (id != 0) {
        table->item(r, E_TOTAL)->setText(
            formatMoney(parseNumber(price) * parseNumber(qty)));
        addColorButton(r);
    }
    applyRowColor(r, color);
    if (skip) applySkipStyle(table, r, E_SKIP, true);
}

void LedgerPage::appendPayRow(int id, const QString &date, const QString &amount,
                              const QString &desc, bool skip)
{
    int r = payTable->rowCount();
    payTable->insertRow(r);
    const QStringList vals = {date, amount, desc, ""};
    for (int c = 0; c < 4; ++c) {
        auto *it = new QTableWidgetItem(vals[c]);
        if (c == P_AMOUNT) it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        if (c == P_SKIP) {
            it->setFlags(it->flags() & ~(Qt::ItemIsEditable | Qt::ItemIsUserCheckable));
            if (id != 0) {
                it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
                it->setCheckState(skip ? Qt::Checked : Qt::Unchecked);
            }
        }
        payTable->setItem(r, c, it);
    }
    payTable->item(r, 0)->setData(Qt::UserRole, id);
    if (skip) applySkipStyle(payTable, r, P_SKIP, true);
}

// Aylığa katılmayan satırlar gri ve italik görünür
void LedgerPage::applySkipStyle(QTableWidget *t, int row, int lastCol, bool skip)
{
    const bool prev = loading;
    loading = true;
    for (int c = 0; c <= lastCol; ++c) {
        if (auto *it = t->item(row, c)) {
            QFont f = it->font();
            f.setItalic(skip);
            it->setFont(f);
            it->setForeground(skip ? QColor("#808080") : QColor(Qt::black));
        }
    }
    loading = prev;
}

void LedgerPage::loadData()
{
    loading = true;
    table->setRowCount(0);
    payTable->setRowCount(0);

    QSqlQuery q;
    q.prepare("SELECT id, entry_date, job_type, unit, unit_price, quantity, description, color, "
              "skip_report "
              "FROM entries WHERE ledger_id = ? ORDER BY id");
    q.addBindValue(m_id);
    q.exec();
    while (q.next())
        appendEntryRow(q.value(0).toInt(), q.value(1).toString(), q.value(2).toString(),
                       q.value(3).toString(), formatMoney(q.value(4).toDouble()),
                       formatQty(q.value(5).toDouble()), q.value(6).toString(),
                       q.value(7).toInt(), q.value(8).toInt() != 0);
    appendEntryRow(0, today(), "", "", "", "", "");

    QSqlQuery p;
    p.prepare("SELECT id, pay_date, amount, description, skip_report FROM payments "
              "WHERE ledger_id = ? ORDER BY id");
    p.addBindValue(m_id);
    p.exec();
    while (p.next())
        appendPayRow(p.value(0).toInt(), p.value(1).toString(),
                     formatMoney(p.value(2).toDouble()), p.value(3).toString(),
                     p.value(4).toInt() != 0);
    appendPayRow(0, today(), "", "");

    loading = false;
    updateTotals();
}

// ------------------------------------------------------------ İş kalemleri
void LedgerPage::entryChanged(int row, int col)
{
    if (loading || col == E_TOTAL || col == E_COLOR) return;
    auto *first = table->item(row, 0);
    if (!first) return;
    int id = first->data(Qt::UserRole).toInt();

    if (col == E_SKIP) { // "Aylığa Katma" kutusu
        auto *ck = table->item(row, E_SKIP);
        if (id == 0 || !ck) return;
        const bool skip = ck->checkState() == Qt::Checked;
        QSqlQuery sq;
        sq.prepare("UPDATE entries SET skip_report = ? WHERE id = ?");
        sq.addBindValue(skip ? 1 : 0);
        sq.addBindValue(id);
        sq.exec();
        applySkipStyle(table, row, E_SKIP, skip);
        return;
    }

    const QString date = cell(table, row, E_DATE), job = cell(table, row, E_JOB),
                  unit = cell(table, row, E_UNIT), priceT = cell(table, row, E_PRICE),
                  qtyT = cell(table, row, E_QTY), desc = cell(table, row, E_DESC);
    const double price = parseNumber(priceT), qty = parseNumber(qtyT);

    QSqlQuery q;
    if (id == 0) {
        if (job.isEmpty() && unit.isEmpty() && priceT.isEmpty() && qtyT.isEmpty() && desc.isEmpty())
            return; // sadece tarih seçildi, henüz kayıt yok
        q.prepare("INSERT INTO entries (ledger_id, entry_date, job_type, unit, unit_price, "
                  "quantity, description, color) VALUES (?,?,?,?,?,?,?,0)");
        q.addBindValue(m_id);
    } else {
        q.prepare("UPDATE entries SET entry_date=?, job_type=?, unit=?, unit_price=?, "
                  "quantity=?, description=? WHERE id=?");
    }
    q.addBindValue(date);
    q.addBindValue(job);
    q.addBindValue(unit);
    q.addBindValue(price);
    q.addBindValue(qty);
    q.addBindValue(desc);
    if (id != 0) q.addBindValue(id);
    if (!q.exec()) {
        QMessageBox::critical(this, "Hata", q.lastError().text());
        return;
    }

    loading = true;
    table->item(row, E_TOTAL)->setText(formatMoney(price * qty));
    // girilen sayıyı Türkçe düzene çevir (1000 -> 1.000,00)
    if (!priceT.trimmed().isEmpty()) table->item(row, E_PRICE)->setText(formatMoney(price));
    if (!qtyT.trimmed().isEmpty()) table->item(row, E_QTY)->setText(formatQty(qty));
    if (id == 0) {
        first->setData(Qt::UserRole, q.lastInsertId().toInt());
        if (auto *ck = table->item(row, E_SKIP)) {
            ck->setFlags(ck->flags() | Qt::ItemIsUserCheckable);
            ck->setCheckState(Qt::Unchecked);
        }
        addColorButton(row);
        appendEntryRow(0, today(), "", "", "", "", "");
    }
    loading = false;
    updateTotals();
}

void LedgerPage::deleteEntry()
{
    int row = table->currentRow();
    if (row < 0) return;
    int id = table->item(row, 0)->data(Qt::UserRole).toInt();
    if (id == 0) return;
    if (QMessageBox::question(this, "Satır Sil", "Seçili iş satırı silinsin mi?")
        != QMessageBox::Yes) return;
    QSqlQuery q;
    q.prepare("DELETE FROM entries WHERE id = ?");
    q.addBindValue(id);
    q.exec();
    loadData();
}

// ------------------------------------------------------------ Ödemeler
void LedgerPage::payChanged(int row, int col)
{
    if (loading) return;
    auto *first = payTable->item(row, 0);
    if (!first) return;
    int id = first->data(Qt::UserRole).toInt();

    if (col == P_SKIP) { // "Aylığa Katma" kutusu
        auto *ck = payTable->item(row, P_SKIP);
        if (id == 0 || !ck) return;
        const bool skip = ck->checkState() == Qt::Checked;
        QSqlQuery sq;
        sq.prepare("UPDATE payments SET skip_report = ? WHERE id = ?");
        sq.addBindValue(skip ? 1 : 0);
        sq.addBindValue(id);
        sq.exec();
        applySkipStyle(payTable, row, P_SKIP, skip);
        return;
    }

    const QString date = cell(payTable, row, P_DATE), amountT = cell(payTable, row, P_AMOUNT),
                  desc = cell(payTable, row, P_DESC);
    if (id == 0 && amountT.trimmed().isEmpty()) return; // tutar girilince kaydedilir
    const double amount = parseNumber(amountT);

    QSqlQuery q;
    if (id == 0) {
        q.prepare("INSERT INTO payments (ledger_id, pay_date, amount, description) "
                  "VALUES (?,?,?,?)");
        q.addBindValue(m_id);
    } else {
        q.prepare("UPDATE payments SET pay_date=?, amount=?, description=? WHERE id=?");
    }
    q.addBindValue(date);
    q.addBindValue(amount);
    q.addBindValue(desc);
    if (id != 0) q.addBindValue(id);
    if (!q.exec()) {
        QMessageBox::critical(this, "Hata", q.lastError().text());
        return;
    }

    loading = true;
    if (!amountT.trimmed().isEmpty()) payTable->item(row, P_AMOUNT)->setText(formatMoney(amount));
    if (id == 0) {
        first->setData(Qt::UserRole, q.lastInsertId().toInt());
        if (auto *ck = payTable->item(row, P_SKIP)) {
            ck->setFlags(ck->flags() | Qt::ItemIsUserCheckable);
            ck->setCheckState(Qt::Unchecked);
        }
        appendPayRow(0, today(), "", "");
    }
    loading = false;
    updateTotals();

    if (!closed && m_total > 0 && m_remaining <= 0.005) emit balanceCleared();
}

void LedgerPage::deletePayment()
{
    int row = payTable->currentRow();
    if (row < 0) return;
    int id = payTable->item(row, 0)->data(Qt::UserRole).toInt();
    if (id == 0) return;
    if (QMessageBox::question(this, "Ödeme Sil", "Seçili ödeme kaydı silinsin mi?")
        != QMessageBox::Yes) return;
    QSqlQuery q;
    q.prepare("DELETE FROM payments WHERE id = ?");
    q.addBindValue(id);
    q.exec();
    loadData();
}

// ------------------------------------------------------------ Toplamlar
void LedgerPage::kdvChanged()
{
    QSqlQuery q;
    q.prepare("UPDATE ledgers SET kdv_rate = ? WHERE id = ?");
    q.addBindValue(kdvRate->value());
    q.addBindValue(m_id);
    q.exec();
    updateTotals();
}

void LedgerPage::updateTotals()
{
    double total = 0;
    for (int r = 0; r < table->rowCount(); ++r)
        total += parseNumber(cell(table, r, E_PRICE)) * parseNumber(cell(table, r, E_QTY));
    double paid = 0;
    for (int r = 0; r < payTable->rowCount(); ++r)
        paid += parseNumber(cell(payTable, r, P_AMOUNT));

    double kdv = total * kdvRate->value() / 100.0;
    double grand = total + kdv;
    m_total = total;
    m_remaining = grand - paid;

    totalLabel->setText(money(total));
    kdvLabel->setText(money(kdv));
    grandLabel->setText(money(grand));
    paidLabel->setText(money(paid));
    remainLabel->setText(money(m_remaining));
    remainLabel->setStyleSheet(m_remaining > 0.005
                                   ? "color:#c0392b; font-weight:bold;"
                                   : "color:#1e8449; font-weight:bold;");
}

// ------------------------------------------------------------ PDF raporu
QString LedgerPage::reportHtml(const QString &headerHtml) const
{
    auto esc = [](const QString &s) { return s.toHtmlEscaped(); };
    auto td = [&](const QString &text, const QString &bg, const QString &align = QStringLiteral("left")) {
        return QString("<td bgcolor='%1' align='%2'>%3</td>").arg(bg, align, esc(text));
    };

    QString h = "<html><head><meta charset='utf-8'></head>"
                "<body style=\"font-family:Arial,sans-serif; font-size:10pt;\">";
    h += headerHtml;
    h += "<h3>" + esc(title) + (closed ? " (Kapalı)" : "") + "</h3>";

    // İş kalemleri
    h += "<table border='1' cellspacing='0' cellpadding='4' width='100%'><thead>"
         "<tr><th bgcolor='#E6E6E6'>İşlem Tarihi</th><th bgcolor='#E6E6E6'>Yapılan İşin Cinsi</th>"
         "<th bgcolor='#E6E6E6'>Birimi</th><th bgcolor='#E6E6E6'>Birim Fiyatı</th>"
         "<th bgcolor='#E6E6E6'>Miktarı</th><th bgcolor='#E6E6E6'>Toplam Tutar</th>"
         "<th bgcolor='#E6E6E6'>Açıklama</th></tr></thead><tbody>";
    double total = 0;
    for (int r = 0; r < table->rowCount(); ++r) {
        auto *first = table->item(r, 0);
        if (!first || first->data(Qt::UserRole).toInt() == 0) continue;
        const QString bg = kRowColors[qBound(0, first->data(Qt::UserRole + 1).toInt(),
                                             int(kRowColors.size()) - 1)];
        double price = parseNumber(cell(table, r, E_PRICE));
        double qty = parseNumber(cell(table, r, E_QTY));
        total += price * qty;
        h += "<tr>" + td(cell(table, r, E_DATE), bg) + td(cell(table, r, E_JOB), bg)
           + td(cell(table, r, E_UNIT), bg) + td(formatMoney(price), bg, "right")
           + td(formatQty(qty), bg, "right")
           + td(formatMoney(price * qty), bg, "right")
           + td(cell(table, r, E_DESC), bg) + "</tr>";
    }
    h += "</tbody></table>";

    // Ödemeler
    double paid = 0;
    QString payRows;
    for (int r = 0; r < payTable->rowCount(); ++r) {
        auto *first = payTable->item(r, 0);
        if (!first || first->data(Qt::UserRole).toInt() == 0) continue;
        double a = parseNumber(cell(payTable, r, P_AMOUNT));
        paid += a;
        payRows += "<tr>" + td(cell(payTable, r, P_DATE), "#FFFFFF")
                 + td(formatMoney(a), "#FFFFFF", "right")
                 + td(cell(payTable, r, P_DESC), "#FFFFFF") + "</tr>";
    }
    if (!payRows.isEmpty()) {
        h += "<h4>Alınan Ödemeler</h4>"
             "<table border='1' cellspacing='0' cellpadding='4' width='60%'><thead><tr>"
             "<th bgcolor='#E6E6E6'>Ödeme Tarihi</th><th bgcolor='#E6E6E6'>Alınan Tutar</th>"
             "<th bgcolor='#E6E6E6'>Açıklama</th></tr></thead><tbody>" + payRows
           + "</tbody></table>";
    }

    // Özet
    double kdv = total * kdvRate->value() / 100.0;
    double grand = total + kdv;
    auto row = [&](const QString &k, const QString &v, bool bold = false) {
        QString b1 = bold ? "<b>" : "", b2 = bold ? "</b>" : "";
        return QString("<tr><td>%1%2%3</td><td align='right'>%1%4%3</td></tr>")
            .arg(b1, esc(k), b2, esc(v));
    };
    h += "<br><table border='1' cellspacing='0' cellpadding='4' width='45%' align='right'>";
    h += row("Toplam Tutar", money(total), true);
    h += row(QString("KDV (%%1)").arg(kdvRate->value(), 0, 'f', 0), money(kdv));
    h += row("KDV Dahil Toplam", money(grand), true);
    h += row("Alınan Ödemeler", money(paid));
    h += row("Kalan Bakiye", money(grand - paid), true);
    h += "</table></body></html>";
    return h;
}
