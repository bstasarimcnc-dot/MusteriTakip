#pragma once
#include <QMainWindow>
#include <QSqlDatabase>

class QListWidget;
class QListWidgetItem;
class QTableWidget;
class QLineEdit;
class QLabel;
class QDoubleSpinBox;
class QPushButton;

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
    void cellChanged(int row, int col);
    void deleteRow();
    void updateTotals();

private:
    void initDb();
    void buildUi();
    void loadCustomers(int selectId = -1);
    void loadLedger();
    void appendRow(int id, const QString &date, const QString &job, const QString &unit,
                   const QString &price, const QString &qty, const QString &desc);
    void setRightPanelEnabled(bool on);
    QString cellText(int row, int col) const;
    static double parseNumber(const QString &s);

    QSqlDatabase db;
    int currentCustomerId = -1;
    bool loading = false;

    QListWidget *customerList;
    QLineEdit *nameEdit, *phoneEdit, *addressEdit;
    QTableWidget *table;
    QLabel *totalLabel, *kdvLabel, *grandLabel;
    QDoubleSpinBox *kdvRate;
    QPushButton *deleteRowBtn;
    QWidget *rightPanel;
};
