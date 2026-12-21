#pragma once
#include <QDialog>
#include <QList>

class QComboBox;
class QLabel;
class QTableWidget;

// Aylık görünüm: her ay için yapılan iş, KDV, tahsilat, fark ve kümülatif bakiye.
// Veriyi doğrudan veritabanından okur; cari sayfalarının açık/kapalı olması fark etmez.
class MonthlyReportDialog : public QDialog
{
    Q_OBJECT
public:
    // customerId < 0 ise sadece "Tüm müşteriler" seçeneği sunulur.
    MonthlyReportDialog(int customerId, const QString &customerName, QWidget *parent = nullptr);

private:
    struct Row {
        int year = 0, month = 0;
        double net = 0;        // KDV hariç iş tutarı
        double gross = 0;      // KDV dahil iş tutarı
        double paid = 0;       // o ay yapılan tahsilat
        double cumulative = 0; // başlangıçtan o aya kadar kalan bakiye
    };

    void loadData();   // veritabanını okur, yıl listesini doldurur
    void refill();     // seçili yıla göre tabloyu çizer

    QComboBox *scopeCombo;
    QComboBox *yearCombo;
    QTableWidget *table;
    QLabel *note;
    QLabel *skipNote;
    QList<Row> m_rows;
};
