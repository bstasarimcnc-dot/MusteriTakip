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
const int E_DATE = 0, E_JOB = 1, E_UNIT = 2, E_PRICE = 3, E_QTY = 4, E_TOTAL = 5, E_DESC = 6;
const int P_DATE = 0, P_AMOUNT = 1, P_DESC = 2;

QString today() { return QDate::currentDate().toString("dd.MM.yyyy"); }
QString money(double v) { return QString::number(v, 'f', 2) + " TL"; }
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
    table = new QTableWidget(0, 7);
    table->setHorizontalHeaderLabels({"İşlem Tarihi", "Yapılan İşin Cinsi", "Birimi",
                                      "Birim Fiyatı", "Miktarı", "Toplam Tutar", "Açıklama"});
    table->setAlternatingRowColors(true);
    table->horizontalHeader()->setStretchLastSection(true);
    table->setColumnWidth(E_DATE, 100);
    table->setColumnWidth(E_JOB, 220);
    table->setColumnWidth(E_UNIT, 80);
    table->setColumnWidth(E_PRICE, 100);
    table->setColumnWidth(E_QTY, 90);
    table->setColumnWidth(E_TOTAL, 110);
    table->setItemDelegateForColumn(E_DATE, new DateDelegate(table));
    lay->addWidget(table, 3);

    deleteEntryBtn = new QPushButton("Seçili İş Satırını Sil");
    auto *r1 = new QHBoxLayout;
    r1->addStretch();
    r1->addWidget(deleteEntryBtn);
    lay->addLayout(r1);

    // --- Alt kısım: ödemeler + hesap özeti
    auto *payBox = new QGroupBox("Alınan Ödemeler");
    auto *pv = new QVBoxLayout(payBox);
    payTable = new QTableWidget(0, 3);
    payTable->setHorizontalHeaderLabels({"Ödeme Tarihi", "Alınan Tutar", "Açıklama"});
    payTable->setAlternatingRowColors(true);
    payTable->horizontalHeader()->setStretchLastSection(true);
    payTable->setColumnWidth(P_DATE, 110);
    payTable->setColumnWidth(P_AMOUNT, 110);
    payTable->setItemDelegateForColumn(P_DATE, new DateDelegate(payTable));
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

    // KDV oranı bu sayfaya ait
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
}

// ------------------------------------------------------------ Satır ekleme
void LedgerPage::appendEntryRow(int id, const QString &date, const QString &job,
                                const QString &unit, const QString &price,
                                const QString &qty, const QString &desc)
{
    int r = table->rowCount();
    table->insertRow(r);
    const QStringList vals = {date, job, unit, price, qty, "", desc};
    for (int c = 0; c < 7; ++c) {
        auto *it = new QTableWidgetItem(vals[c]);
        if (c == E_PRICE || c == E_QTY || c == E_TOTAL)
            it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        if (c == E_TOTAL) it->setFlags(it->flags() & ~Qt::ItemIsEditable);
        table->setItem(r, c, it);
    }
    table->item(r, 0)->setData(Qt::UserRole, id);
    if (id != 0)
        table->item(r, E_TOTAL)->setText(
            QString::number(parseNumber(price) * parseNumber(qty), 'f', 2));
}

void LedgerPage::appendPayRow(int id, const QString &date, const QString &amount,
                              const QString &desc)
{
    int r = payTable->rowCount();
    payTable->insertRow(r);
    const QStringList vals = {date, amount, desc};
    for (int c = 0; c < 3; ++c) {
        auto *it = new QTableWidgetItem(vals[c]);
        if (c == P_AMOUNT) it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        payTable->setItem(r, c, it);
    }
    payTable->item(r, 0)->setData(Qt::UserRole, id);
}

void LedgerPage::loadData()
{
    loading = true;
    table->setRowCount(0);
    payTable->setRowCount(0);

    QSqlQuery q;
    q.prepare("SELECT id, entry_date, job_type, unit, unit_price, quantity, description "
              "FROM entries WHERE ledger_id = ? ORDER BY id");
    q.addBindValue(m_id);
    q.exec();
    while (q.next())
        appendEntryRow(q.value(0).toInt(), q.value(1).toString(), q.value(2).toString(),
                       q.value(3).toString(), QString::number(q.value(4).toDouble(), 'f', 2),
                       QString::number(q.value(5).toDouble(), 'g', 10), q.value(6).toString());
    appendEntryRow(0, today(), "", "", "", "", "");

    QSqlQuery p;
    p.prepare("SELECT id, pay_date, amount, description FROM payments "
              "WHERE ledger_id = ? ORDER BY id");
    p.addBindValue(m_id);
    p.exec();
    while (p.next())
        appendPayRow(p.value(0).toInt(), p.value(1).toString(),
                     QString::number(p.value(2).toDouble(), 'f', 2), p.value(3).toString());
    appendPayRow(0, today(), "", "");

    loading = false;
    updateTotals();
}

// ------------------------------------------------------------ İş kalemleri
void LedgerPage::entryChanged(int row, int col)
{
    if (loading || col == E_TOTAL) return;
    auto *first = table->item(row, 0);
    if (!first) return;
    int id = first->data(Qt::UserRole).toInt();

    const QString date = cell(table, row, E_DATE), job = cell(table, row, E_JOB),
                  unit = cell(table, row, E_UNIT), priceT = cell(table, row, E_PRICE),
                  qtyT = cell(table, row, E_QTY), desc = cell(table, row, E_DESC);
    const double price = parseNumber(priceT), qty = parseNumber(qtyT);

    QSqlQuery q;
    if (id == 0) {
        if (job.isEmpty() && unit.isEmpty() && priceT.isEmpty() && qtyT.isEmpty() && desc.isEmpty())
            return; // sadece tarih seçildi, henüz kayıt yok
        q.prepare("INSERT INTO entries (ledger_id, entry_date, job_type, unit, unit_price, "
                  "quantity, description) VALUES (?,?,?,?,?,?,?)");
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
    table->item(row, E_TOTAL)->setText(QString::number(price * qty, 'f', 2));
    if (id == 0) {
        first->setData(Qt::UserRole, q.lastInsertId().toInt());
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
void LedgerPage::payChanged(int row, int)
{
    if (loading) return;
    auto *first = payTable->item(row, 0);
    if (!first) return;
    int id = first->data(Qt::UserRole).toInt();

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
    if (id == 0) {
        first->setData(Qt::UserRole, q.lastInsertId().toInt());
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
