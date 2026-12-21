#include "monthlyreport.h"

#include <QColor>
#include <QComboBox>
#include <QFont>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QMap>
#include <QPushButton>
#include <QSqlQuery>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {
const QStringList kMonthNames = {"Ocak", "Şubat", "Mart", "Nisan", "Mayıs", "Haziran",
                                 "Temmuz", "Ağustos", "Eylül", "Ekim", "Kasım", "Aralık"};

QString money(double v)
{
    return QLocale(QLocale::Turkish, QLocale::Turkey).toString(v, 'f', 2);
}
} // namespace

MonthlyReportDialog::MonthlyReportDialog(int customerId, const QString &customerName,
                                         QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Aylık Görünüm");
    resize(1020, 580);

    auto *lay = new QVBoxLayout(this);

    scopeCombo = new QComboBox;
    if (customerId >= 0)
        scopeCombo->addItem("Seçili müşteri: " + customerName, customerId);
    scopeCombo->addItem("Tüm müşteriler", -1);
    yearCombo = new QComboBox;

    auto *top = new QHBoxLayout;
    top->addWidget(new QLabel("Kapsam:"));
    top->addWidget(scopeCombo);
    top->addSpacing(20);
    top->addWidget(new QLabel("Yıl:"));
    top->addWidget(yearCombo);
    top->addStretch();
    lay->addLayout(top);

    table = new QTableWidget(0, 7);
    table->setHorizontalHeaderLabels({"Ay", "Yapılan İş\n(KDV Hariç)", "KDV",
                                      "Yapılan İş\n(KDV Dahil)", "Tahsilat",
                                      "Aylık Fark\n(İş − Tahsilat)", "Kümülatif\nFark"});
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setAlternatingRowColors(true);
    table->verticalHeader()->setVisible(false);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    lay->addWidget(table, 1);

    note = new QLabel;
    note->setWordWrap(true);
    lay->addWidget(note);

    skipNote = new QLabel;
    skipNote->setWordWrap(true);
    skipNote->setStyleSheet("color:#666;");
    lay->addWidget(skipNote);

    auto *help = new QLabel(
        "Yapılan iş, kalemlerin İşlem Tarihi'ne göre; tahsilat, Ödeme Tarihi'ne göre ilgili aya "
        "yazılır. Aylık Fark pozitifse o ay tahsil edilenden fazla iş yapılmıştır (kırmızı). "
        "Cari sayfasında \"Aylığa Katma\" işaretlenen satırlar bu tabloya katılmaz.");
    help->setWordWrap(true);
    help->setStyleSheet("color:#666;");
    lay->addWidget(help);

    auto *closeBtn = new QPushButton("Kapat");
    auto *bottom = new QHBoxLayout;
    bottom->addStretch();
    bottom->addWidget(closeBtn);
    lay->addLayout(bottom);

    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    connect(scopeCombo, &QComboBox::currentIndexChanged, this, [this]() { loadData(); });
    connect(yearCombo, &QComboBox::currentIndexChanged, this, [this]() { refill(); });

    loadData();
}

void MonthlyReportDialog::loadData()
{
    const int cid = scopeCombo->currentData().toInt();
    const QString custWork = cid >= 0 ? " AND l.customer_id = ?" : "";

    QMap<int, Row> byMonth; // anahtar: yıl*100 + ay
    int badWork = 0, badPay = 0;

    auto addTo = [&](const QString &ys, const QString &ms) -> Row * {
        bool okY, okM;
        int y = ys.toInt(&okY), m = ms.toInt(&okM);
        if (!okY || !okM || y < 1900 || y > 2200 || m < 1 || m > 12) return nullptr;
        Row &r = byMonth[y * 100 + m];
        r.year = y;
        r.month = m;
        return &r;
    };

    // Yapılan iş (tarih biçimi: gg.aa.yyyy)
    {
        QSqlQuery q;
        q.prepare("SELECT substr(e.entry_date,7,4), substr(e.entry_date,4,2), "
                  "SUM(e.unit_price * e.quantity), "
                  "SUM(e.unit_price * e.quantity * (1 + COALESCE(l.kdv_rate,20) / 100.0)), "
                  "COUNT(*) "
                  "FROM entries e JOIN ledgers l ON l.id = e.ledger_id "
                  "WHERE length(e.entry_date) = 10 AND e.skip_report = 0" + custWork + " GROUP BY 1, 2");
        if (cid >= 0) q.addBindValue(cid);
        q.exec();
        while (q.next()) {
            if (Row *r = addTo(q.value(0).toString(), q.value(1).toString())) {
                r->net += q.value(2).toDouble();
                r->gross += q.value(3).toDouble();
            } else {
                badWork += q.value(4).toInt();
            }
        }
        QSqlQuery b;
        b.prepare("SELECT COUNT(*) FROM entries e JOIN ledgers l ON l.id = e.ledger_id "
                  "WHERE (e.entry_date IS NULL OR length(e.entry_date) <> 10) "
                  "AND e.unit_price * e.quantity <> 0 AND e.skip_report = 0" + custWork);
        if (cid >= 0) b.addBindValue(cid);
        b.exec();
        if (b.next()) badWork += b.value(0).toInt();
    }

    // Tahsilat
    {
        QSqlQuery q;
        q.prepare("SELECT substr(p.pay_date,7,4), substr(p.pay_date,4,2), SUM(p.amount), COUNT(*) "
                  "FROM payments p JOIN ledgers l ON l.id = p.ledger_id "
                  "WHERE length(p.pay_date) = 10 AND p.skip_report = 0" + custWork + " GROUP BY 1, 2");
        if (cid >= 0) q.addBindValue(cid);
        q.exec();
        while (q.next()) {
            if (Row *r = addTo(q.value(0).toString(), q.value(1).toString()))
                r->paid += q.value(2).toDouble();
            else
                badPay += q.value(3).toInt();
        }
        QSqlQuery b;
        b.prepare("SELECT COUNT(*) FROM payments p JOIN ledgers l ON l.id = p.ledger_id "
                  "WHERE (p.pay_date IS NULL OR length(p.pay_date) <> 10) AND p.amount <> 0 "
                  "AND p.skip_report = 0"
                  + custWork);
        if (cid >= 0) b.addBindValue(cid);
        b.exec();
        if (b.next()) badPay += b.value(0).toInt();
    }

    // "Aylığa Katma" işaretli kayıtlar: tabloya girmez, ama kullanıcı görsün diye toplamı yazılır
    {
        QSqlQuery s1, s2;
        s1.prepare("SELECT COUNT(*), COALESCE(SUM(e.unit_price * e.quantity), 0) "
                   "FROM entries e JOIN ledgers l ON l.id = e.ledger_id "
                   "WHERE e.skip_report = 1" + custWork);
        if (cid >= 0) s1.addBindValue(cid);
        s1.exec();
        s2.prepare("SELECT COUNT(*), COALESCE(SUM(p.amount), 0) "
                   "FROM payments p JOIN ledgers l ON l.id = p.ledger_id "
                   "WHERE p.skip_report = 1" + custWork);
        if (cid >= 0) s2.addBindValue(cid);
        s2.exec();
        int wc = 0, pc = 0;
        double wsum = 0, psum = 0;
        if (s1.next()) { wc = s1.value(0).toInt(); wsum = s1.value(1).toDouble(); }
        if (s2.next()) { pc = s2.value(0).toInt(); psum = s2.value(1).toDouble(); }
        if (wc + pc > 0)
            skipNote->setText(QString("Aylığa katılmayan (işaretli) kayıtlar, tüm yıllar: %1 iş kalemi "
                                      "(%2 TL, KDV hariç), %3 ödeme (%4 TL).")
                                  .arg(wc).arg(money(wsum)).arg(pc).arg(money(psum)));
        else
            skipNote->clear();
    }

    // Kümülatif fark: tüm yıllar üzerinden kronolojik toplam (yıl filtresinden etkilenmez)
    m_rows.clear();
    double running = 0;
    for (Row r : byMonth) { // QMap anahtara göre sıralı gezer
        running += r.gross - r.paid;
        r.cumulative = running;
        m_rows.append(r);
    }

    if (badWork + badPay > 0) {
        note->setText(QString("Uyarı: Tarihi okunamayan kayıtlar toplamlara dahil edilmedi "
                              "(iş kalemi: %1, ödeme: %2). Cari sayfasında bu satırların "
                              "tarihini düzeltin.").arg(badWork).arg(badPay));
        note->setStyleSheet("background:#fdebd0; color:#7e5109; padding:6px; border-radius:4px;");
    } else {
        note->clear();
        note->setStyleSheet("");
    }

    // Yıl listesi (en yeni yıl üstte); mevcut seçimi mümkünse koru
    const int prevYear = yearCombo->currentData().toInt();
    QList<int> years;
    for (const Row &r : m_rows)
        if (!years.contains(r.year)) years.prepend(r.year);

    yearCombo->blockSignals(true);
    yearCombo->clear();
    yearCombo->addItem("Tüm yıllar", 0);
    for (int y : years) yearCombo->addItem(QString::number(y), y);
    int idx = yearCombo->findData(prevYear);
    yearCombo->setCurrentIndex(idx >= 0 ? idx : 0);
    yearCombo->blockSignals(false);

    refill();
}

void MonthlyReportDialog::refill()
{
    const int year = yearCombo->currentData().toInt(); // 0 = tüm yıllar

    table->setRowCount(0);
    double tNet = 0, tGross = 0, tPaid = 0;

    auto put = [&](int row, int col, const QString &text, bool bold, const QColor &fg,
                   const QColor &bg) {
        auto *it = new QTableWidgetItem(text);
        it->setTextAlignment(col == 0 ? (Qt::AlignLeft | Qt::AlignVCenter)
                                      : (Qt::AlignRight | Qt::AlignVCenter));
        if (bold) {
            QFont f = it->font();
            f.setBold(true);
            it->setFont(f);
        }
        if (fg.isValid()) it->setForeground(fg);
        if (bg.isValid()) it->setBackground(bg);
        table->setItem(row, col, it);
    };

    const QColor red("#c0392b"), green("#1e8449");

    for (const Row &r : m_rows) {
        if (year != 0 && r.year != year) continue;
        const int row = table->rowCount();
        table->insertRow(row);
        const double diff = r.gross - r.paid;
        put(row, 0, QString("%1 %2").arg(kMonthNames[r.month - 1]).arg(r.year), false, QColor(), QColor());
        put(row, 1, money(r.net), false, QColor(), QColor());
        put(row, 2, money(r.gross - r.net), false, QColor(), QColor());
        put(row, 3, money(r.gross), false, QColor(), QColor());
        put(row, 4, money(r.paid), false, QColor(), QColor());
        put(row, 5, money(diff), true, diff > 0.005 ? red : green, QColor());
        put(row, 6, money(r.cumulative), true, r.cumulative > 0.005 ? red : green, QColor());
        tNet += r.net;
        tGross += r.gross;
        tPaid += r.paid;
    }

    // Toplam satırı
    const int row = table->rowCount();
    table->insertRow(row);
    const QColor grey("#E6E6E6");
    const double tDiff = tGross - tPaid;
    put(row, 0, year == 0 ? "TOPLAM" : QString("TOPLAM (%1)").arg(year), true, QColor(), grey);
    put(row, 1, money(tNet), true, QColor(), grey);
    put(row, 2, money(tGross - tNet), true, QColor(), grey);
    put(row, 3, money(tGross), true, QColor(), grey);
    put(row, 4, money(tPaid), true, QColor(), grey);
    put(row, 5, money(tDiff), true, tDiff > 0.005 ? red : green, grey);
    put(row, 6, "", true, QColor(), grey);
}
