#pragma once
#include <QMainWindow>
#include <QSqlDatabase>

class QListWidget;
class QListWidgetItem;
class QLineEdit;
class QPushButton;
class QTabWidget;
class LedgerPage;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

private slots:
    void addCustomer();
    void deleteCustomer();
    void searchCustomer();
    void customerChanged(QListWidgetItem *current, QListWidgetItem *previous);
    void saveCustomerInfo();

    void newLedger();
    void toggleLedgerClosed();
    void deleteLedger();
    void renameLedger(int tabIndex);
    void updateLedgerButtons();
    void onBalanceCleared(LedgerPage *page);

    void exportPdf();
    void sendLedger();
    void showMonthly();

private:
    void initDb();
    void buildUi();
    void loadCustomers(int selectId = -1);
    void loadLedgers(int selectLedgerId = -1);
    void addLedgerTab(int id, const QString &title, bool closed);
    int createLedger(const QString &title);
    void setLedgerClosed(LedgerPage *page, bool closed);
    void refreshTabTitle(int index);
    QString nextLedgerTitle() const;
    LedgerPage *currentPage() const;
    void setRightPanelEnabled(bool on);

    QString pdfFileBaseName() const;
    bool makePdf(LedgerPage *page, const QString &path);
    static void showInFolder(const QString &path);

    QSqlDatabase db;
    int currentCustomerId = -1;

    QListWidget *customerList;
    QLineEdit *nameEdit, *phoneEdit, *emailEdit, *addressEdit;
    QTabWidget *tabs;
    QPushButton *newLedgerBtn, *toggleBtn, *deleteLedgerBtn, *pdfBtn, *sendBtn;
    QWidget *rightPanel;
};
