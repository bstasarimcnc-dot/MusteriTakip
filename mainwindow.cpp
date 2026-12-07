#include "mainwindow.h"
#include "ledgerpage.h"

#include <QApplication>
#include <QDate>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSplitter>
#include <QSqlError>
#include <QSqlQuery>
#include <QTabWidget>
#include <QVBoxLayout>

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent)
{
    setWindowTitle("Müşteri Cari Takip");
    resize(1250, 780);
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
           "name TEXT NOT NULL, phone TEXT, address TEXT)");

    // Eski sürüm (entries.customer_id) varsa yeni yapıya taşı
    bool oldSchema = false;
    q.exec("PRAGMA table_info(entries)");
    while (q.next())
        if (q.value(1).toString() == "customer_id") oldSchema = true;
    if (oldSchema) q.exec("ALTER TABLE entries RENAME TO entries_old");

    q.exec("CREATE TABLE IF NOT EXISTS ledgers ("
           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
           "customer_id INTEGER NOT NULL REFERENCES customers(id) ON DELETE CASCADE,"
           "title TEXT, closed INTEGER DEFAULT 0, kdv_rate REAL DEFAULT 20,"
           "created_date TEXT)");
    q.exec("CREATE TABLE IF NOT EXISTS entries ("
           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
           "ledger_id INTEGER NOT NULL REFERENCES ledgers(id) ON DELETE CASCADE,"
           "entry_date TEXT, job_type TEXT, unit TEXT,"
           "unit_price REAL DEFAULT 0, quantity REAL DEFAULT 0, description TEXT)");
    q.exec("CREATE TABLE IF NOT EXISTS payments ("
           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
           "ledger_id INTEGER NOT NULL REFERENCES ledgers(id) ON DELETE CASCADE,"
           "pay_date TEXT, amount REAL DEFAULT 0, description TEXT)");

    if (oldSchema) {
        q.exec("INSERT INTO ledgers (customer_id, title, created_date) "
               "SELECT DISTINCT customer_id, 'Cari 1', '' FROM entries_old");
        q.exec("INSERT INTO entries (ledger_id, entry_date, job_type, unit, unit_price, "
               "quantity, description) "
               "SELECT l.id, o.entry_date, o.job_type, o.unit, o.unit_price, o.quantity, "
               "o.description FROM entries_old o JOIN ledgers l ON l.customer_id = o.customer_id "
               "ORDER BY o.id");
        q.exec("DROP TABLE entries_old");
    }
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

    // Sağ panel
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

    newLedgerBtn = new QPushButton("Yeni Cari Sayfası Aç");
    toggleBtn = new QPushButton("Sayfayı Kapat");
    deleteLedgerBtn = new QPushButton("Sayfayı Sil");
    auto *btnRow = new QHBoxLayout;
    btnRow->addWidget(newLedgerBtn);
    btnRow->addWidget(toggleBtn);
    btnRow->addWidget(deleteLedgerBtn);
    btnRow->addStretch();
    rv->addLayout(btnRow);

    tabs = new QTabWidget;
    rv->addWidget(tabs, 1);

    auto *splitter = new QSplitter;
    splitter->addWidget(left);
    splitter->addWidget(rightPanel);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({260, 990});
    setCentralWidget(splitter);

    connect(addBtn, &QPushButton::clicked, this, &MainWindow::addCustomer);
    connect(delBtn, &QPushButton::clicked, this, &MainWindow::deleteCustomer);
    connect(searchBtn, &QPushButton::clicked, this, &MainWindow::searchCustomer);
    connect(customerList, &QListWidget::currentItemChanged, this, &MainWindow::customerChanged);
    connect(nameEdit, &QLineEdit::editingFinished, this, &MainWindow::saveCustomerInfo);
    connect(phoneEdit, &QLineEdit::editingFinished, this, &MainWindow::saveCustomerInfo);
    connect(addressEdit, &QLineEdit::editingFinished, this, &MainWindow::saveCustomerInfo);
    connect(newLedgerBtn, &QPushButton::clicked, this, &MainWindow::newLedger);
    connect(toggleBtn, &QPushButton::clicked, this, &MainWindow::toggleLedgerClosed);
    connect(deleteLedgerBtn, &QPushButton::clicked, this, &MainWindow::deleteLedger);
    connect(tabs, &QTabWidget::currentChanged, this, &MainWindow::updateLedgerButtons);
    connect(tabs, &QTabWidget::tabBarDoubleClicked, this, &MainWindow::renameLedger);

    setRightPanelEnabled(false);
}

void MainWindow::setRightPanelEnabled(bool on)
{
    rightPanel->setEnabled(on);
    if (!on) {
        nameEdit->clear();
        phoneEdit->clear();
        addressEdit->clear();
        while (tabs->count()) {
            QWidget *w = tabs->widget(0);
            tabs->removeTab(0);
            w->deleteLater();
        }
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
            "\"" + it->text() + "\" müşterisi ve TÜM cari sayfaları silinecek. Emin misiniz?")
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
    loadLedgers();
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

// ---------------------------------------------------------------- Cari sayfaları
LedgerPage *MainWindow::currentPage() const
{
    return qobject_cast<LedgerPage *>(tabs->currentWidget());
}

QString MainWindow::nextLedgerTitle() const
{
    QSqlQuery q(db);
    q.prepare("SELECT COUNT(*) FROM ledgers WHERE customer_id = ?");
    q.addBindValue(currentCustomerId);
    q.exec();
    int n = q.next() ? q.value(0).toInt() : 0;
    return QString("Cari %1").arg(n + 1);
}

int MainWindow::createLedger(const QString &title)
{
    QSqlQuery q(db);
    q.prepare("INSERT INTO ledgers (customer_id, title, closed, kdv_rate, created_date) "
              "VALUES (?,?,0,20,?)");
    q.addBindValue(currentCustomerId);
    q.addBindValue(title);
    q.addBindValue(QDate::currentDate().toString("dd.MM.yyyy"));
    q.exec();
    return q.lastInsertId().toInt();
}

void MainWindow::loadLedgers(int selectLedgerId)
{
    while (tabs->count()) {
        QWidget *w = tabs->widget(0);
        tabs->removeTab(0);
        w->deleteLater();
    }

    auto fill = [&]() {
        QSqlQuery q(db);
        q.prepare("SELECT id, title, closed FROM ledgers WHERE customer_id = ? ORDER BY id");
        q.addBindValue(currentCustomerId);
        q.exec();
        int count = 0;
        while (q.next()) {
            addLedgerTab(q.value(0).toInt(), q.value(1).toString(), q.value(2).toInt() != 0);
            ++count;
        }
        return count;
    };

    if (fill() == 0) { // müşterinin hiç sayfası yoksa ilk sayfayı aç
        createLedger("Cari 1");
        fill();
    }

    int target = tabs->count() - 1; // varsayılan: en son sayfa
    for (int i = 0; i < tabs->count(); ++i) {
        auto *p = qobject_cast<LedgerPage *>(tabs->widget(i));
        if (p && p->ledgerId() == selectLedgerId) target = i;
    }
    tabs->setCurrentIndex(target);
    updateLedgerButtons();
}

void MainWindow::addLedgerTab(int id, const QString &title, bool closed)
{
    auto *page = new LedgerPage(id, title, closed);
    connect(page, &LedgerPage::balanceCleared, this,
            [this, page]() { onBalanceCleared(page); }, Qt::QueuedConnection);
    int idx = tabs->addTab(page, title);
    refreshTabTitle(idx);
}

void MainWindow::refreshTabTitle(int index)
{
    auto *p = qobject_cast<LedgerPage *>(tabs->widget(index));
    if (!p) return;
    tabs->setTabText(index, p->closed ? p->title + "  (Kapalı)" : p->title);
}

void MainWindow::updateLedgerButtons()
{
    auto *p = currentPage();
    newLedgerBtn->setEnabled(currentCustomerId >= 0);
    toggleBtn->setEnabled(p != nullptr);
    deleteLedgerBtn->setEnabled(p != nullptr);
    toggleBtn->setText(p && p->closed ? "Sayfayı Yeniden Aç" : "Sayfayı Kapat");
}

void MainWindow::newLedger()
{
    if (currentCustomerId < 0) return;
    bool ok;
    QString title = QInputDialog::getText(this, "Yeni Cari Sayfası", "Sayfa adı:",
                                          QLineEdit::Normal, nextLedgerTitle(), &ok).trimmed();
    if (!ok) return;
    if (title.isEmpty()) title = nextLedgerTitle();
    int id = createLedger(title);
    loadLedgers(id);
}

void MainWindow::setLedgerClosed(LedgerPage *page, bool closed)
{
    QSqlQuery q(db);
    q.prepare("UPDATE ledgers SET closed = ? WHERE id = ?");
    q.addBindValue(closed ? 1 : 0);
    q.addBindValue(page->ledgerId());
    q.exec();
    page->setReadOnly(closed);
    refreshTabTitle(tabs->indexOf(page));
    updateLedgerButtons();
}

void MainWindow::toggleLedgerClosed()
{
    auto *p = currentPage();
    if (!p) return;
    if (!p->closed && p->remaining() > 0.005) {
        if (QMessageBox::question(this, "Sayfayı Kapat",
                QString("Bu sayfada %1 TL bakiye kalmış görünüyor. Yine de kapatılsın mı?")
                    .arg(QString::number(p->remaining(), 'f', 2))) != QMessageBox::Yes)
            return;
    }
    setLedgerClosed(p, !p->closed);
}

void MainWindow::onBalanceCleared(LedgerPage *page)
{
    if (page->closed || tabs->indexOf(page) < 0) return;
    auto r = QMessageBox::question(this, "Bakiye Kapandı",
        "Bu cari sayfasının bakiyesi sıfırlandı.\n\n"
        "Sayfayı kapatıp yeni bir cari sayfası açmak ister misiniz?\n"
        "(Hayır derseniz sayfa açık kalır.)");
    if (r != QMessageBox::Yes) return;
    setLedgerClosed(page, true);
    int id = createLedger(nextLedgerTitle());
    loadLedgers(id);
}

void MainWindow::deleteLedger()
{
    auto *p = currentPage();
    if (!p) return;
    if (QMessageBox::question(this, "Sayfayı Sil",
            "\"" + p->title + "\" sayfası, içindeki tüm iş ve ödeme kayıtlarıyla birlikte "
            "silinecek. Emin misiniz?") != QMessageBox::Yes) return;
    QSqlQuery q(db);
    q.prepare("DELETE FROM ledgers WHERE id = ?");
    q.addBindValue(p->ledgerId());
    q.exec();
    loadLedgers();
}

void MainWindow::renameLedger(int tabIndex)
{
    auto *p = qobject_cast<LedgerPage *>(tabs->widget(tabIndex));
    if (!p) return;
    bool ok;
    QString title = QInputDialog::getText(this, "Sayfa Adı", "Yeni ad:", QLineEdit::Normal,
                                          p->title, &ok).trimmed();
    if (!ok || title.isEmpty()) return;
    QSqlQuery q(db);
    q.prepare("UPDATE ledgers SET title = ? WHERE id = ?");
    q.addBindValue(title);
    q.addBindValue(p->ledgerId());
    q.exec();
    p->title = title;
    refreshTabTitle(tabIndex);
}
