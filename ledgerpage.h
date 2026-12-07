#pragma once
#include <QDateEdit>
#include <QStyledItemDelegate>
#include <QWidget>

class QTableWidget;
class QLabel;
class QDoubleSpinBox;
class QPushButton;

// "1.234,5" / "12,5" / "12.5" -> double
inline double parseNumber(const QString &s)
{
    QString t = s.trimmed();
    t.replace(',', '.');
    bool ok;
    double v = t.toDouble(&ok);
    return ok ? v : 0.0;
}

// Tarih hücrelerinde takvimli seçici açar
class DateDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &,
                          const QModelIndex &) const override
    {
        auto *e = new QDateEdit(parent);
        e->setCalendarPopup(true);
        e->setDisplayFormat("dd.MM.yyyy");
        return e;
    }
    void setEditorData(QWidget *editor, const QModelIndex &index) const override
    {
        QDate d = QDate::fromString(index.data(Qt::EditRole).toString(), "dd.MM.yyyy");
        if (!d.isValid()) d = QDate::currentDate();
        static_cast<QDateEdit *>(editor)->setDate(d);
    }
    void setModelData(QWidget *editor, QAbstractItemModel *model,
                      const QModelIndex &index) const override
    {
        model->setData(index, static_cast<QDateEdit *>(editor)->date().toString("dd.MM.yyyy"));
    }
};

// Tek bir cari sayfası: iş kalemleri + alınan ödemeler + hesap özeti.
// Her sayfa kendi verisiyle çalışır, diğer sayfalardan bağımsızdır.
class LedgerPage : public QWidget
{
    Q_OBJECT
public:
    explicit LedgerPage(int ledgerId, const QString &title, bool closed, QWidget *parent = nullptr);

    int ledgerId() const { return m_id; }
    double remaining() const { return m_remaining; }
    void setReadOnly(bool ro);

    QString title;
    bool closed = false;

signals:
    void balanceCleared(); // ödeme sonrası bakiye sıfırlandı

private slots:
    void entryChanged(int row, int col);
    void payChanged(int row, int col);
    void deleteEntry();
    void deletePayment();
    void kdvChanged();
    void updateTotals();

private:
    void loadData();
    void appendEntryRow(int id, const QString &date, const QString &job, const QString &unit,
                        const QString &price, const QString &qty, const QString &desc);
    void appendPayRow(int id, const QString &date, const QString &amount, const QString &desc);

    int m_id;
    bool loading = false;
    double m_total = 0, m_remaining = 0;

    QLabel *banner;
    QTableWidget *table, *payTable;
    QPushButton *deleteEntryBtn, *deletePayBtn;
    QDoubleSpinBox *kdvRate;
    QLabel *totalLabel, *kdvLabel, *grandLabel, *paidLabel, *remainLabel;
};
