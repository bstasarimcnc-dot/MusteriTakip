#include "mainwindow.h"

#include <QApplication>
#include <QDate>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSplitter>
#include <QSqlError>
#include <QSqlQuery>
#include <QTableWidget>
#include <QVBoxLayout>

static const int COL_DATE = 0, COL_JOB = 1, COL_UNIT = 2, COL_PRICE = 3,
                 COL_QTY = 4, COL_TOTAL = 5, COL_DESC = 6;

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent)
{
    setWindowTitle("Müşteri Cari Takip");
    resize(1200, 700);
    initDb();
    buildUi();
    loadCustomers();
}

// ---------------------------------------------------------------- Veritabanı
void MainWindow::initDb()
{
    db = QSqlDatabase::addDatabase("QSQLITE");
    db.setDatabaseName(QApplication::applicationDirPath() + "/cari.db");
    if (!db.open()) {
        QMessageBox::critical(this, "Hata", "Veritabanı açılamadı:\n" + db.lastError().text());
        return;
    }
    QSqlQuery q(db);
    q.exec("PRAGMA foreign_keys = ON");
    q.exec("CREATE TABLE IF NOT EXISTS customers ("
           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
           "name TEXT NOT NULL,"
           "phone TEXT,"
           "address TEXT)");
    q.exec("CREATE TABLE IF NOT EXISTS entries ("
           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
           "customer_id INTEGER NOT NULL REFERENCES customers(id) ON DELETE CASCADE,"
           "entry_date TEXT,"
           "job_type TEXT,"
           "unit TEXT,"
           "unit_price REAL DEFAULT 0,"
           "quantity REAL DEFAULT 0,"
           "description TEXT)");
}

// ---------------------------------------------------------------- Arayüz
void MainWindow::buildUi()
{
    // Sol panel
    auto *left = new QWidget;
    auto *lv = new QVBoxLayout(left);
    auto *addBtn = new QPushButton("Yeni Müşteri Ekle");
    auto *delBtn = new QPushButton("Müşteri Sil");
    auto *searchBtn = new QPushButton("Müşteri Ara");
    for (auto *b : {addBtn, delBtn, searchBtn}) b->setMinimumHeight(40);
    customerList = new QListWidget;
    lv->addWidget(addBtn);
    lv->addWidget(delBtn);
    lv->addWidget(searchBtn);
    lv->addWidget(new QLabel("Müşteriler:"));
    lv->addWidget(customerList, 1);

    // Sağ panel (cari defteri)
    rightPanel = new QWidget;
    auto *rv = new QVBoxLayout(rightPanel);

    nameEdit = new QLineEdit;
    phoneEdit = new QLineEdit;
    addressEdit = new QLineEdit;
    auto *form = new QFormLayout;
    form->addRow("Müşteri Adı:", nameEdit);
    form->addRow("Telefon No:", phoneEdit);
    form->addRow("Adres:", addressEdit);
    rv->addLayout(form);

    table = new QTableWidget(0, 7);
    table->setHorizontalHeaderLabels({"İşlem Tarihi", "Yapılan İşin Cinsi", "Birimi",
                                      "Birim Fiyatı", "Miktarı", "Toplam Tutar", "Açıklama"});
    table->setAlternatingRowColors(true);
    table->setSelectionBehavior(QAbstractItemView::SelectItems);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    table->horizontalHeader()->setStretchLastSection(true);
    table->setColumnWidth(COL_DATE, 100);
    table->setColumnWidth(COL_JOB, 220);
    table->setColumnWidth(COL_UNIT, 80);
    table->setColumnWidth(COL_PRICE, 100);
    table->setColumnWidth(COL_QTY, 90);
    table->setColumnWidth(COL_TOTAL, 110);
    rv->addWidget(table, 1);

    deleteRowBtn = new QPushButton("Seçili Satırı Sil");
    kdvRate = new QDoubleSpinBox;
    kdvRate->setRange(0, 100);
    kdvRate->setValue(20);
    kdvRate->setSuffix(" %");
    totalLabel = new QLabel;
    kdvLabel = new QLabel;
    grandLabel = new QLabel;
    QFont bold = font();
    bold.setBold(true);
    totalLabel->setFont(bold);
    grandLabel->setFont(bold);

    auto *bottom = new QHBoxLayout;
    bottom->addWidget(deleteRowBtn);
    bottom->addStretch();
    auto *totals = new QFormLayout;
    totals->addRow("Toplam Tutar:", totalLabel);
    auto *kdvRow = new QHBoxLayout;
    kdvRow->addWidget(new QLabel("KDV Oranı:"));
    kdvRow->addWidget(kdvRate);
    totals->addRow(kdvRow);
    totals->addRow("KDV Tutarı:", kdvLabel);
    totals->addRow("KDV Dahil Toplam:", grandLabel);
    bottom->addLayout(totals);
    rv->addLayout(bottom);

    auto *splitter = new QSplitter;
    splitter->addWidget(left);
    splitter->addWidget(rightPanel);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({260, 940});
    setCentralWidget(splitter);

    // Bağlantılar
    connect(addBtn, &QPushButton::clicked, this, &MainWindow::addCustomer);
    connect(delBtn, &QPushButton::clicked, this, &MainWindow::deleteCustomer);
    connect(searchBtn, &QPushButton::clicked, this, &MainWindow::searchCustomer);
    connect(customerList, &QListWidget::currentItemChanged, this, &MainWindow::customerChanged);
    connect(nameEdit, &QLineEdit::editingFinished, this, &MainWindow::saveCustomerInfo);
    connect(phoneEdit, &QLineEdit::editingFinished, this, &MainWindow::saveCustomerInfo);
    connect(addressEdit, &QLineEdit::editingFinished, this, &MainWindow::saveCustomerInfo);
    connect(table, &QTableWidget::cellChanged, this, &MainWindow::cellChanged);
    connect(deleteRowBtn, &QPushButton::clicked, this, &MainWindow::deleteRow);
    connect(kdvRate, &QDoubleSpinBox::valueChanged, this, &MainWindow::updateTotals);

    setRightPanelEnabled(false);
}

void MainWindow::setRightPanelEnabled(bool on)
{
    rightPanel->setEnabled(on);
    if (!on) {
        loading = true;
        nameEdit->clear();
        phoneEdit->clear();
        addressEdit->clear();
        table->setRowCount(0);
        loading = false;
        updateTotals();
    }
}

// ---------------------------------------------------------------- Müşteriler
void MainWindow::loadCustomers(int selectId)
{
    customerList->clear();
    QSqlQuery q("SELECT id, name FROM customers ORDER BY name COLLATE NOCASE", db);
    QListWidgetItem *toSelect = nullptr;
    while (q.next()) {
        auto *it = new QListWidgetItem(q.value(1).toString());
        it->setData(Qt::UserRole, q.value(0).toInt());
        customerList->addItem(it);
        if (q.value(0).toInt() == selectId) toSelect = it;
    }
    if (toSelect) customerList->setCurrentItem(toSelect);
}

void MainWindow::addCustomer()
{
    QDialog dlg(this);
    dlg.setWindowTitle("Yeni Müşteri");
    auto *form = new QFormLayout(&dlg);
    auto *n = new QLineEdit, *p = new QLineEdit, *a = new QLineEdit;
    form->addRow("Müşteri Adı:", n);
    form->addRow("Telefon No:", p);
    form->addRow("Adres:", a);
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form->addRow(bb);
    connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;

    if (n->text().trimmed().isEmpty()) {
        QMessageBox::warning(this, "Uyarı", "Müşteri adı boş olamaz.");
        return;
    }
    QSqlQuery q(db);
    q.prepare("INSERT INTO customers (name, phone, address) VALUES (?,?,?)");
    q.addBindValue(n->text().trimmed());
    q.addBindValue(p->text().trimmed());
    q.addBindValue(a->text().trimmed());
    if (!q.exec()) {
        QMessageBox::critical(this, "Hata", q.lastError().text());
        return;
    }
    loadCustomers(q.lastInsertId().toInt());
}

void MainWindow::deleteCustomer()
{
    auto *it = customerList->currentItem();
    if (!it) {
        QMessageBox::information(this, "Bilgi", "Önce listeden bir müşteri seçin.");
        return;
    }
    if (QMessageBox::question(this, "Müşteri Sil",
            "\"" + it->text() + "\" müşterisi ve tüm cari kayıtları silinecek. Emin misiniz?")
        != QMessageBox::Yes) return;

    QSqlQuery q(db);
    q.prepare("DELETE FROM customers WHERE id = ?");
    q.addBindValue(it->data(Qt::UserRole));
    q.exec();
    loadCustomers();
}

void MainWindow::searchCustomer()
{
    bool ok;
    QString text = QInputDialog::getText(this, "Müşteri Ara", "Müşteri adı veya telefon:",
                                         QLineEdit::Normal, "", &ok).trimmed();
    if (!ok || text.isEmpty()) return;

    QSqlQuery q(db);
    q.prepare("SELECT id, name, phone FROM customers WHERE name LIKE ? OR phone LIKE ? "
              "ORDER BY name COLLATE NOCASE");
    q.addBindValue("%" + text + "%");
    q.addBindValue("%" + text + "%");
    q.exec();

    QList<int> ids;
    QStringList labels;
    while (q.next()) {
        ids << q.value(0).toInt();
        labels << q.value(1).toString() + "  (" + q.value(2).toString() + ")";
    }
    if (ids.isEmpty()) {
        QMessageBox::information(this, "Müşteri Ara", "Eşleşen müşteri bulunamadı.");
        return;
    }
    int idx = 0;
    if (ids.size() > 1) {
        QString chosen = QInputDialog::getItem(this, "Müşteri Ara", "Birden fazla sonuç var:",
                                               labels, 0, false, &ok);
        if (!ok) return;
        idx = labels.indexOf(chosen);
    }
    loadCustomers(ids[idx]);
}

void MainWindow::customerChanged(QListWidgetItem *current, QListWidgetItem *)
{
    if (!current) {
        currentCustomerId = -1;
        setRightPanelEnabled(false);
        return;
    }
    currentCustomerId = current->data(Qt::UserRole).toInt();
    QSqlQuery q(db);
    q.prepare("SELECT name, phone, address FROM customers WHERE id = ?");
    q.addBindValue(currentCustomerId);
    q.exec();
    if (q.next()) {
        nameEdit->setText(q.value(0).toString());
        phoneEdit->setText(q.value(1).toString());
        addressEdit->setText(q.value(2).toString());
    }
    rightPanel->setEnabled(true);
    loadLedger();
}

void MainWindow::saveCustomerInfo()
{
    if (currentCustomerId < 0 || nameEdit->text().trimmed().isEmpty()) return;
    QSqlQuery q(db);
    q.prepare("UPDATE customers SET name=?, phone=?, address=? WHERE id=?");
    q.addBindValue(nameEdit->text().trimmed());
    q.addBindValue(phoneEdit->text().trimmed());
    q.addBindValue(addressEdit->text().trimmed());
    q.addBindValue(currentCustomerId);
    q.exec();
    if (auto *it = customerList->currentItem()) it->setText(nameEdit->text().trimmed());
}

// ---------------------------------------------------------------- Cari defteri
double MainWindow::parseNumber(const QString &s)
{
    QString t = s.trimmed();
    t.replace(',', '.');
    bool ok;
    double v = t.toDouble(&ok);
    return ok ? v : 0.0;
}

QString MainWindow::cellText(int row, int col) const
{
    auto *it = table->item(row, col);
    return it ? it->text() : QString();
}

void MainWindow::appendRow(int id, const QString &date, const QString &job, const QString &unit,
                           const QString &price, const QString &qty, const QString &desc)
{
    int r = table->rowCount();
    table->insertRow(r);
    const QStringList vals = {date, job, unit, price, qty, "", desc};
    for (int c = 0; c < 7; ++c) {
        auto *it = new QTableWidgetItem(vals[c]);
        if (c == COL_PRICE || c == COL_QTY || c == COL_TOTAL)
            it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        if (c == COL_TOTAL) it->setFlags(it->flags() & ~Qt::ItemIsEditable);
        table->setItem(r, c, it);
    }
    table->item(r, 0)->setData(Qt::UserRole, id);
    if (id != 0) {
        double total = parseNumber(price) * parseNumber(qty);
        table->item(r, COL_TOTAL)->setText(QString::number(total, 'f', 2));
    }
}

void MainWindow::loadLedger()
{
    loading = true;
    table->setRowCount(0);
    QSqlQuery q(db);
    q.prepare("SELECT id, entry_date, job_type, unit, unit_price, quantity, description "
              "FROM entries WHERE customer_id = ? ORDER BY id");
    q.addBindValue(currentCustomerId);
    q.exec();
    while (q.next()) {
        appendRow(q.value(0).toInt(), q.value(1).toString(), q.value(2).toString(),
                  q.value(3).toString(), QString::number(q.value(4).toDouble(), 'f', 2),
                  QString::number(q.value(5).toDouble(), 'g', 10), q.value(6).toString());
    }
    // Excel gibi: en altta daima boş bir satır
    appendRow(0, QDate::currentDate().toString("dd.MM.yyyy"), "", "", "", "", "");
    loading = false;
    updateTotals();
}

void MainWindow::cellChanged(int row, int col)
{
    if (loading || currentCustomerId < 0 || col == COL_TOTAL) return;
    auto *first = table->item(row, 0);
    if (!first) return;
    int id = first->data(Qt::UserRole).toInt();

    const QString date = cellText(row, COL_DATE), job = cellText(row, COL_JOB),
                  unit = cellText(row, COL_UNIT), priceT = cellText(row, COL_PRICE),
                  qtyT = cellText(row, COL_QTY), desc = cellText(row, COL_DESC);
    const double price = parseNumber(priceT), qty = parseNumber(qtyT);

    QSqlQuery q(db);
    if (id == 0) {
        // Boş satıra ilk veri girildi -> kaydet
        if (job.isEmpty() && unit.isEmpty() && priceT.isEmpty() && qtyT.isEmpty() && desc.isEmpty())
            return;
        q.prepare("INSERT INTO entries (customer_id, entry_date, job_type, unit, unit_price, "
                  "quantity, description) VALUES (?,?,?,?,?,?,?)");
        q.addBindValue(currentCustomerId);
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
    table->item(row, COL_TOTAL)->setText(QString::number(price * qty, 'f', 2));
    if (id == 0) {
        first->setData(Qt::UserRole, q.lastInsertId().toInt());
        appendRow(0, QDate::currentDate().toString("dd.MM.yyyy"), "", "", "", "", "");
    }
    loading = false;
    updateTotals();
}

void MainWindow::deleteRow()
{
    int row = table->currentRow();
    if (row < 0) return;
    int id = table->item(row, 0)->data(Qt::UserRole).toInt();
    if (id == 0) return;
    if (QMessageBox::question(this, "Satır Sil", "Seçili satır silinsin mi?") != QMessageBox::Yes)
        return;
    QSqlQuery q(db);
    q.prepare("DELETE FROM entries WHERE id = ?");
    q.addBindValue(id);
    q.exec();
    loadLedger();
}

void MainWindow::updateTotals()
{
    double total = 0;
    for (int r = 0; r < table->rowCount(); ++r)
        total += parseNumber(cellText(r, COL_PRICE)) * parseNumber(cellText(r, COL_QTY));
    double kdv = total * kdvRate->value() / 100.0;
    totalLabel->setText(QString::number(total, 'f', 2) + " TL");
    kdvLabel->setText(QString::number(kdv, 'f', 2) + " TL");
    grandLabel->setText(QString::number(total + kdv, 'f', 2) + " TL");
}
